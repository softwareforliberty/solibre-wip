#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "files.h"

long files_read(const char *path, char *buf, size_t size)
{
	size_t total = 0;
	int fd = open(path, O_RDONLY | O_CLOEXEC);

	if (fd < 0)
		return -errno;
	for (;;) {
		ssize_t got = read(fd, buf + total, size - 1 - total);

		if (got < 0) {
			int err = errno;

			close(fd);
			return -err;
		}
		if (got == 0)
			break;
		total += (size_t)got;
		if (total == size - 1) {
			close(fd);
			return -EFBIG;
		}
	}
	close(fd);
	buf[total] = '\0';
	return (long)total;
}

int files_exists(const char *path)
{
	struct stat st;

	if (stat(path, &st) != 0)
		return -errno;
	return 0;
}
