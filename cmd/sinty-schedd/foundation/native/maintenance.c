#define _GNU_SOURCE
#include <fcntl.h>
#include <glib.h>
#include <inttypes.h>
#include <linux/fs.h>
#include <linux/nvme_ioctl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/statvfs.h>
#include <unistd.h>

struct scheduler_fs_space {
    uint64_t blocks, available, unit;
};

struct scheduler_nvme_pages {
    unsigned char *identify, *health;
};

extern void sinty_scheduler_care_loop(void);

unsigned char *sinty_scheduler_attr_path(const unsigned char *base, const unsigned char *name,
    const unsigned char *attribute)
{
    return (unsigned char *) g_strconcat((const char *) base, (const char *) name, "/",
        (const char *) attribute, NULL);
}

void sinty_scheduler_sleep(uint32_t seconds)
{
    g_usleep((gulong) seconds * 1000000);
}

int64_t sinty_scheduler_now(void)
{
    return g_get_real_time() / 1000000;
}

bool sinty_scheduler_space(const unsigned char *path, struct scheduler_fs_space *out)
{
    struct statvfs stats;
    if (statvfs((const char *) path, &stats) != 0)
        return false;
    out->blocks = stats.f_blocks;
    out->available = stats.f_bavail;
    out->unit = stats.f_frsize;
    return true;
}

int32_t sinty_scheduler_trim_open(const unsigned char *path)
{
    return open((const char *) path, O_RDONLY);
}

void sinty_scheduler_close(int32_t fd)
{
    close(fd);
}

bool sinty_scheduler_trim_chunk(int32_t fd, uint64_t start, uint64_t length, uint64_t minimum)
{
    struct fstrim_range range = { .start = start, .len = length, .minlen = minimum };
    return ioctl(fd, FITRIM, &range) == 0;
}

bool sinty_scheduler_nvme_pages(const unsigned char *path, struct scheduler_nvme_pages *pages)
{
    int fd = open((const char *) path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return false;
    void *identify = NULL;
    void *health = NULL;
    bool ok = false;
    if (posix_memalign(&identify, 4096, 4096) == 0 && posix_memalign(&health, 4096, 512) == 0) {
        struct nvme_admin_cmd command = {
            .opcode = 0x06, .addr = (uintptr_t) identify,
            .data_len = 4096, .cdw10 = 1, .timeout_ms = 5000,
        };
        if (ioctl(fd, NVME_IOCTL_ADMIN_CMD, &command) == 0) {
            command = (struct nvme_admin_cmd) {
                .opcode = 0x02, .nsid = UINT32_MAX, .addr = (uintptr_t) health,
                .data_len = 512, .cdw10 = (127 << 16) | 2, .timeout_ms = 5000,
            };
            ok = ioctl(fd, NVME_IOCTL_ADMIN_CMD, &command) == 0;
        }
    }
    close(fd);
    if (!ok) {
        free(identify);
        free(health);
        return false;
    }
    pages->identify = identify;
    pages->health = health;
    return true;
}

void sinty_scheduler_nvme_release(struct scheduler_nvme_pages *pages)
{
    free(pages->identify);
    free(pages->health);
}

void sinty_scheduler_save_nvme(const unsigned char *path, const unsigned char *data, size_t count)
{
    g_mkdir_with_parents("/run/sinty-scheduler", 0755);
    g_file_set_contents_full((const char *) path, (const char *) data, (gssize) count,
        G_FILE_SET_CONTENTS_CONSISTENT, 0644, NULL);
}

void sinty_scheduler_trim_warning(uint64_t offset)
{
    g_printerr("warning: trim stopped at %" PRIu64 "\n", offset);
}

void sinty_scheduler_f2fs_warning(const unsigned char *attribute)
{
    g_printerr("warning: f2fs %s: write refused\n", (const char *) attribute);
}

void sinty_scheduler_care_status(bool collecting, uint64_t free_segments)
{
    g_printerr("info: f2fs collection %s, %" PRIu64 " free segments\n",
        collecting ? "on" : "off", free_segments);
}

static gpointer care_thread(gpointer unused)
{
    (void) unused;
    sinty_scheduler_care_loop();
    return NULL;
}

void sinty_scheduler_start_care(void)
{
    g_thread_new("disk-care", care_thread, NULL);
}
