#include <fcntl.h>
#include <stddef.h>
#include <unistd.h>

int sinty_scheduler_write_file(const unsigned char *path, const unsigned char *text, size_t count)
{
    int fd = open((const char *) path, O_WRONLY);
    if (fd < 0)
        return 0;
    const ssize_t written = write(fd, text, count);
    close(fd);
    return written >= 0 && (size_t) written == count;
}
