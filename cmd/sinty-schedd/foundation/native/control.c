#define _GNU_SOURCE
#include <fcntl.h>
#include <glib.h>
#include <stdbool.h>
#include <stdint.h>
#include <sys/utsname.h>
#include <unistd.h>

struct scheduler_runtime {
    bool enabled;
    uint32_t scan_source;
};

static struct scheduler_runtime runtime;

extern void sinty_scheduler_scan(void);

struct scheduler_runtime *sinty_scheduler_runtime(void)
{
    return &runtime;
}

int32_t sinty_scheduler_exists(const unsigned char *path)
{
    return g_file_test((const char *) path, G_FILE_TEST_EXISTS);
}

unsigned char *sinty_scheduler_modules_path(void)
{
    struct utsname name;
    if (uname(&name) != 0)
        return NULL;
    return (unsigned char *) g_strdup_printf("/lib/modules/%s/modules.dep", name.release);
}

bool sinty_scheduler_modprobe(bool remove)
{
    char *argv[] = { "/usr/sbin/modprobe", "-r", "sinty_scheduler", NULL };
    if (!remove) {
        argv[1] = argv[2];
        argv[2] = NULL;
    }
    int status = 0;
    GError *error = NULL;
    if (!g_spawn_sync(NULL, argv, NULL, G_SPAWN_DEFAULT, NULL, NULL, NULL, NULL, &status, &error)) {
        g_printerr("warning: modprobe: %s\n", error ? error->message : "failed");
        g_clear_error(&error);
        return false;
    }
    return g_spawn_check_wait_status(status, NULL);
}

void sinty_scheduler_persist(const unsigned char *path, const unsigned char *text, size_t count)
{
    const char *directory = "/var/lib/sinty-scheduler";
    g_mkdir_with_parents(directory, 0755);
    const GFileSetContentsFlags flags = G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE;
    if (!g_file_set_contents_full((const char *) path, (const char *) text, (gssize) count,
                                   flags, 0644, NULL))
        return;

    const int fd = open(directory, O_RDONLY | O_DIRECTORY);
    if (fd >= 0) {
        fsync(fd);
        close(fd);
    }
}

static gboolean scan(gpointer unused)
{
    (void) unused;
    sinty_scheduler_scan();
    return G_SOURCE_CONTINUE;
}

uint32_t sinty_scheduler_scan_start(void)
{
    return g_timeout_add_seconds(2, scan, NULL);
}

void sinty_scheduler_scan_stop(uint32_t source)
{
    g_source_remove(source);
}
