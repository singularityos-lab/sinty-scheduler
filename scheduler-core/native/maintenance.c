#define _GNU_SOURCE
#include <fcntl.h>
#include <linux/fs.h>
#include <linux/nvme_ioctl.h>
#include <stdbool.h>
#include <stdint.h>
#include <sys/ioctl.h>
#include <sys/statvfs.h>
#include <unistd.h>

struct scheduler_fs_space {
    uint64_t blocks, available, unit;
};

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

int32_t sinty_scheduler_nvme_open(const unsigned char *path)
{
    return open((const char *) path, O_RDONLY | O_CLOEXEC);
}

bool sinty_scheduler_nvme_command(int32_t fd, uint8_t opcode, uint32_t nsid,
    uint32_t cdw10, unsigned char *data, uint32_t length, uint32_t timeout)
{
    struct nvme_admin_cmd command = {
        .opcode = opcode, .nsid = nsid, .addr = (uintptr_t) data,
        .data_len = length, .cdw10 = cdw10, .timeout_ms = timeout,
    };
    return ioctl(fd, NVME_IOCTL_ADMIN_CMD, &command) == 0;
}
