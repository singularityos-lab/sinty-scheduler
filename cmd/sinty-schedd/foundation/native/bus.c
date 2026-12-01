#define _GNU_SOURCE
#include <gio/gio.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/syscall.h>
#include <unistd.h>

#define BUS_NAME "dev.sinty.Scheduler"
#define BUS_PATH "/dev/sinty/Scheduler"
#define BUS_INTERFACE "dev.sinty.Scheduler1"
#define BUS_ACTION "dev.sinty.scheduler.manage"
#define IOPRIO_IDLE (3 << 13)

static const char xml[] =
    "<node>"
    "  <interface name='" BUS_INTERFACE "'>"
    "    <property name='Installed' type='b' access='read'/>"
    "    <property name='Enabled' type='b' access='read'/>"
    "    <method name='SetEnabled'><arg name='enabled' type='b' direction='in'/></method>"
    "    <method name='SetClasses'><arg name='classes' type='a{ss}' direction='in'/></method>"
    "    <method name='GetStats'><arg name='stats' type='a{sx}' direction='out'/></method>"
    "    <method name='Announce'><arg name='threads' type='au' direction='in'/></method>"
    "    <method name='GetBackground'><arg name='processes' type='a{uau}' direction='out'/></method>"
    "  </interface>"
    "</node>";

struct call {
    GDBusMethodInvocation *invocation;
    GVariant *params;
    int32_t request;
};

struct announcement {
    uint32_t pid;
    GArray *threads;
};

struct class_argument {
    const char *path;
    const char *name;
};

struct thread_argument {
    uint32_t id;
};

extern void sinty_scheduler_bus_method(struct call *, const unsigned char *);
extern int32_t sinty_scheduler_bus_property(const unsigned char *);
extern void sinty_scheduler_bus_owner_changed(const unsigned char *, const unsigned char *);
extern void sinty_scheduler_bus_policy(struct call *, int32_t);
extern void sinty_scheduler_bus_peer(struct call *, int32_t, bool, uint32_t);
extern void sinty_scheduler_read_stats(GHashTable *);
extern bool sinty_scheduler_enabled(void);

static GDBusConnection *connection;
static GHashTable *announced;

static void call_free(struct call *call)
{
    g_variant_unref(call->params);
    g_object_unref(call->invocation);
    g_free(call);
}

void sinty_scheduler_bus_reply(struct call *call)
{
    g_dbus_method_invocation_return_value(call->invocation, NULL);
    call_free(call);
}

void sinty_scheduler_bus_error(struct call *call, const unsigned char *name,
    const unsigned char *message)
{
    g_dbus_method_invocation_return_dbus_error(call->invocation, (const char *) name,
        (const char *) message);
    call_free(call);
}

static void announcement_free(gpointer data)
{
    struct announcement *entry = data;
    g_array_unref(entry->threads);
    g_free(entry);
}

static void add_announced(GHashTable *totals)
{
    GHashTableIter iter;
    gpointer value;
    intptr_t threads = 0;
    g_hash_table_iter_init(&iter, announced);
    while (g_hash_table_iter_next(&iter, NULL, &value)) {
        struct announcement *entry = value;
        threads += entry->threads->len;
    }
    g_hash_table_insert(totals, g_strdup("announced_processes"),
        (void *) (intptr_t) g_hash_table_size(announced));
    g_hash_table_insert(totals, g_strdup("announced_threads"), (void *) threads);
}

void sinty_scheduler_bus_stats(struct call *call)
{
    GHashTable *totals = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    GVariantBuilder entries;
    g_variant_builder_init(&entries, G_VARIANT_TYPE("a{sx}"));
    sinty_scheduler_read_stats(totals);
    add_announced(totals);
    GHashTableIter iter;
    gpointer name, value;
    g_hash_table_iter_init(&iter, totals);
    while (g_hash_table_iter_next(&iter, &name, &value))
        g_variant_builder_add(&entries, "{sx}", (const char *) name, (int64_t) (intptr_t) value);
    g_dbus_method_invocation_return_value(call->invocation, g_variant_new("(a{sx})", &entries));
    g_hash_table_unref(totals);
    call_free(call);
}

void sinty_scheduler_bus_background(struct call *call)
{
    GVariantBuilder entries;
    g_variant_builder_init(&entries, G_VARIANT_TYPE("a{uau}"));
    GHashTableIter iter;
    gpointer value;
    g_hash_table_iter_init(&iter, announced);
    while (g_hash_table_iter_next(&iter, NULL, &value)) {
        const struct announcement *entry = value;
        GVariantBuilder threads;
        g_variant_builder_init(&threads, G_VARIANT_TYPE("au"));
        for (guint i = 0; i < entry->threads->len; ++i)
            g_variant_builder_add(&threads, "u", g_array_index(entry->threads, uint32_t, i));
        g_variant_builder_add(&entries, "{uau}", entry->pid, &threads);
    }
    g_dbus_method_invocation_return_value(call->invocation, g_variant_new("(a{uau})", &entries));
    call_free(call);
}

static void by_peer(GObject *source, GAsyncResult *result, gpointer data)
{
    struct call *call = data;
    GError *error = NULL;
    GVariant *reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, &error);
    if (!reply && call->request == 2) {
        g_dbus_method_invocation_take_error(call->invocation, error);
        call_free(call);
        return;
    }
    uint32_t id = 0;
    bool found = reply != NULL;
    if (reply) {
        g_variant_get(reply, "(u)", &id);
        g_variant_unref(reply);
    }
    g_clear_error(&error);
    sinty_scheduler_bus_peer(call, call->request, found, id);
}

void sinty_scheduler_bus_ask_peer(struct call *call, int32_t request)
{
    call->request = request;
    const char *sender = g_dbus_method_invocation_get_sender(call->invocation);
    const char *method = request == 2 ? "GetConnectionUnixProcessID" : "GetConnectionUnixUser";
    g_dbus_connection_call(connection, "org.freedesktop.DBus", "/org/freedesktop/DBus",
        "org.freedesktop.DBus", method, g_variant_new("(s)", sender), G_VARIANT_TYPE("(u)"),
        G_DBUS_CALL_FLAGS_NONE, -1, NULL, by_peer, call);
}

static void by_polkit(GObject *source, GAsyncResult *result, gpointer data)
{
    struct call *call = data;
    GError *error = NULL;
    GVariant *reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, &error);
    int32_t status;
    if (reply) {
        gboolean allowed, challenge;
        g_variant_get(reply, "((bba{ss}))", &allowed, &challenge, NULL);
        status = allowed ? 1 : 0;
        g_variant_unref(reply);
    } else {
        bool missing = g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_SERVICE_UNKNOWN) ||
            g_error_matches(error, G_DBUS_ERROR, G_DBUS_ERROR_NAME_HAS_NO_OWNER);
        status = missing ? -1 : -2;
    }
    g_clear_error(&error);
    sinty_scheduler_bus_policy(call, status);
}

void sinty_scheduler_bus_check_policy(struct call *call)
{
    GVariantBuilder subject, details;
    g_variant_builder_init(&subject, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_init(&details, G_VARIANT_TYPE("a{ss}"));
    const char *sender = g_dbus_method_invocation_get_sender(call->invocation);
    g_variant_builder_add(&subject, "{sv}", "name", g_variant_new_string(sender));
    GVariant *args = g_variant_new("((sa{sv})sa{ss}us)", "system-bus-name", &subject,
        BUS_ACTION, &details, 1u, "");
    g_dbus_connection_call(connection, "org.freedesktop.PolicyKit1",
        "/org/freedesktop/PolicyKit1/Authority", "org.freedesktop.PolicyKit1.Authority",
        "CheckAuthorization", args, G_VARIANT_TYPE("((bba{ss}))"),
        G_DBUS_CALL_FLAGS_NO_AUTO_START, 120000, NULL, by_polkit, call);
}

bool sinty_scheduler_bus_session_tracking(void)
{
    return g_file_test("/run/systemd/seats", G_FILE_TEST_IS_DIR) != 0;
}

bool sinty_scheduler_bus_enabled_value(struct call *call)
{
    gboolean enabled;
    g_variant_get(call->params, "(b)", &enabled);
    return enabled != 0;
}

void sinty_scheduler_bus_emit_enabled(void)
{
    if (!connection)
        return;
    GVariantBuilder entries;
    g_variant_builder_init(&entries, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_add(&entries, "{sv}", "Enabled", g_variant_new_boolean(sinty_scheduler_enabled()));
    const char *empty[] = { NULL };
    g_dbus_connection_emit_signal(connection, NULL, BUS_PATH, "org.freedesktop.DBus.Properties",
        "PropertiesChanged", g_variant_new("(sa{sv}^as)", BUS_INTERFACE, &entries, empty), NULL);
}

GVariantIter *sinty_scheduler_bus_arguments(struct call *call, bool threads)
{
    GVariantIter *iter;
    g_variant_get(call->params, threads ? "(au)" : "(a{ss})", &iter);
    return iter;
}

bool sinty_scheduler_bus_next_class(GVariantIter *iter, struct class_argument *entry)
{
    return g_variant_iter_next(iter, "{&s&s}", &entry->path, &entry->name) != 0;
}

bool sinty_scheduler_bus_next_thread(GVariantIter *iter, struct thread_argument *entry)
{
    return g_variant_iter_next(iter, "u", &entry->id) != 0;
}

void sinty_scheduler_bus_close_arguments(GVariantIter *iter)
{
    g_variant_iter_free(iter);
}

bool sinty_scheduler_bus_own_thread(uint32_t pid, uint32_t tid)
{
    char path[64];
    g_snprintf(path, sizeof(path), "/proc/%u/task/%u", pid, tid);
    return g_file_test(path, G_FILE_TEST_IS_DIR) != 0;
}

void sinty_scheduler_bus_lower_thread(uint32_t tid)
{
    syscall(SYS_ioprio_set, 1, tid, IOPRIO_IDLE);
}

GArray *sinty_scheduler_bus_new_thread_list(void)
{
    return g_array_new(FALSE, FALSE, sizeof(uint32_t));
}

void sinty_scheduler_bus_add_thread(GArray *list, uint32_t tid)
{
    g_array_append_val(list, tid);
}

void sinty_scheduler_bus_remember(struct call *call, uint32_t pid, GArray *list)
{
    const char *sender = g_dbus_method_invocation_get_sender(call->invocation);
    if (list->len == 0) {
        g_array_unref(list);
        g_hash_table_remove(announced, sender);
        return;
    }
    struct announcement *entry = g_new(struct announcement, 1);
    entry->pid = pid;
    entry->threads = list;
    g_hash_table_insert(announced, g_strdup(sender), entry);
}

void sinty_scheduler_bus_forget(const unsigned char *name)
{
    g_hash_table_remove(announced, name);
}

static void owner_changed(GDBusConnection *conn, const char *sender, const char *path,
    const char *iface, const char *signal, GVariant *params, gpointer data)
{
    (void) conn;
    (void) sender;
    (void) path;
    (void) iface;
    (void) signal;
    (void) data;
    const char *name, *old, *owner;
    g_variant_get(params, "(&s&s&s)", &name, &old, &owner);
    sinty_scheduler_bus_owner_changed((const unsigned char *) name, (const unsigned char *) owner);
}

static void method_call(GDBusConnection *conn, const char *sender, const char *path,
    const char *iface, const char *method, GVariant *params, GDBusMethodInvocation *inv,
    gpointer data)
{
    (void) conn;
    (void) sender;
    (void) path;
    (void) iface;
    (void) data;
    struct call *call = g_new0(struct call, 1);
    call->invocation = g_object_ref(inv);
    call->params = g_variant_ref(params);
    sinty_scheduler_bus_method(call, (const unsigned char *) method);
}

static GVariant *get_property(GDBusConnection *conn, const char *sender, const char *path,
    const char *iface, const char *name, GError **error, gpointer data)
{
    (void) conn;
    (void) sender;
    (void) path;
    (void) iface;
    (void) error;
    (void) data;
    int32_t result = sinty_scheduler_bus_property((const unsigned char *) name);
    return result < 0 ? NULL : g_variant_new_boolean(result != 0);
}

static void fatal(GError *error)
{
    fprintf(stderr, "sinty-schedd: %s\n", error->message);
    exit(1);
}

static void acquired(GDBusConnection *conn, const char *name, gpointer data)
{
    (void) name;
    (void) data;
    static const GDBusInterfaceVTable vtable = {
        .method_call = method_call,
        .get_property = get_property,
    };
    GError *error = NULL;
    GDBusNodeInfo *info = g_dbus_node_info_new_for_xml(xml, &error);
    if (!info)
        fatal(error);
    if (!g_dbus_connection_register_object(conn, BUS_PATH, info->interfaces[0], &vtable,
            NULL, NULL, &error))
        fatal(error);
    g_dbus_node_info_unref(info);
    connection = conn;
    g_dbus_connection_signal_subscribe(conn, "org.freedesktop.DBus", "org.freedesktop.DBus",
        "NameOwnerChanged", "/org/freedesktop/DBus", NULL, G_DBUS_SIGNAL_FLAGS_NONE,
        owner_changed, NULL, NULL);
}

static void lost(GDBusConnection *conn, const char *name, gpointer data)
{
    (void) conn;
    (void) name;
    g_main_loop_quit(data);
}

void sinty_scheduler_bus_restore_warning(void)
{
    g_printerr("warning: sinty-schedd: the kernel module could not be loaded\n");
}

void sinty_scheduler_bus_run(void)
{
    announced = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, announcement_free);
    GMainLoop *loop = g_main_loop_new(NULL, FALSE);
    g_bus_own_name(G_BUS_TYPE_SYSTEM, BUS_NAME, G_BUS_NAME_OWNER_FLAGS_NONE, acquired, NULL,
        lost, loop, NULL);
    g_main_loop_run(loop);
}
