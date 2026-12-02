#define _GNU_SOURCE
#include <fcntl.h>
#include <glib.h>
#include <stdbool.h>
#include <stdint.h>
#include <sys/syscall.h>
#include <sys/utsname.h>
#include <unistd.h>

struct scheduler_runtime {
    bool enabled;
    void *limits, *marked;
};

static struct scheduler_runtime runtime;

struct scheduler_runtime *sinty_scheduler_runtime(void)
{
    return &runtime;
}

unsigned char *sinty_scheduler_kernel_release(void)
{
    struct utsname name;
    if (uname(&name) != 0)
        return NULL;
    return (unsigned char *) g_strdup(name.release);
}

void sinty_scheduler_sync_directory(const unsigned char *directory)
{
    const int fd = open((const char *) directory, O_RDONLY | O_DIRECTORY);
    if (fd >= 0) {
        fsync(fd);
        close(fd);
    }
}

void sinty_scheduler_lower_thread(uint32_t tid)
{
    syscall(SYS_ioprio_set, 1, tid, 3 << 13);
}
