#include <fcntl.h>
#include <glib.h>
#include <stddef.h>
#include <unistd.h>

struct scheduler_file {
    unsigned char *data;
    size_t count;
};

static GHashTable *request_sizes;
static GHashTable *marked;

void sinty_scheduler_limits_init(void)
{
    request_sizes = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    marked = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
}

void *sinty_scheduler_dir_open(const unsigned char *path)
{
    return g_dir_open((const char *) path, 0, NULL);
}

void sinty_scheduler_dir_close(void *dir)
{
    g_dir_close(dir);
}

const unsigned char *sinty_scheduler_dir_next(void *dir)
{
    return (const unsigned char *) g_dir_read_name(dir);
}

int sinty_scheduler_read_file(const unsigned char *path, struct scheduler_file *out)
{
    char *data;
    size_t count;
    if (!g_file_get_contents((const char *) path, &data, &count, NULL))
        return 0;
    out->data = (unsigned char *) data;
    out->count = count;
    return 1;
}

int sinty_scheduler_write_file(const unsigned char *path, const unsigned char *text, size_t count)
{
    int fd = open((const char *) path, O_WRONLY);
    if (fd < 0)
        return 0;
    const ssize_t written = write(fd, text, count);
    close(fd);
    return written >= 0 && (size_t) written == count;
}

unsigned char *sinty_scheduler_queue_path(const unsigned char *device, const unsigned char *property)
{
    return (unsigned char *) g_strconcat("/sys/block/", device, "/queue/", property, NULL);
}

const unsigned char *sinty_scheduler_limit_lookup(const unsigned char *device)
{
    return g_hash_table_lookup(request_sizes, device);
}

void sinty_scheduler_limit_remember(const unsigned char *device,
    const unsigned char *size, size_t length)
{
    g_hash_table_insert(request_sizes, g_strdup((const char *) device),
        g_strndup((const char *) size, length));
}

void sinty_scheduler_limit_forget(const unsigned char *device)
{
    g_hash_table_remove(request_sizes, device);
}

void sinty_scheduler_release(void *value)
{
    g_free(value);
}

void sinty_scheduler_warn_queue(const unsigned char *device)
{
    g_printerr("warning: sinty-schedd: %s refused the scheduler\n", (const char *) device);
}

unsigned char *sinty_scheduler_join_path(const unsigned char *a, const unsigned char *b,
    const unsigned char *c)
{
    return (unsigned char *) g_strconcat((const char *) a, (const char *) b, (const char *) c, NULL);
}

int sinty_scheduler_is_dir(const unsigned char *path)
{
    return g_file_test((const char *) path, G_FILE_TEST_IS_DIR);
}

unsigned char *sinty_scheduler_buffer(size_t count)
{
    return g_malloc(count);
}

int sinty_scheduler_scope_marked(const unsigned char *path)
{
    return g_hash_table_contains(marked, path);
}

void sinty_scheduler_scope_remember(const unsigned char *path)
{
    g_hash_table_add(marked, g_strdup((const char *) path));
}

void sinty_scheduler_scopes_clear(void)
{
    g_hash_table_remove_all(marked);
}
