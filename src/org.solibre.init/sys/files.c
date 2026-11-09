#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../core/path.h"
#include "files.h"

#define PROBE_PATH_BYTES 256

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

int files_stat(const char *path)
{
	struct stat st;

	if (stat(path, &st) != 0)
		return -errno;
	return 0;
}

int files_names(const char *path, char *pool, size_t pool_size,
		const char **names, size_t cap, size_t *n)
{
	size_t used = 0;
	struct dirent *entry;
	DIR *dir = opendir(path);
	int err = 0;

	*n = 0;
	if (!dir)
		return -errno;
	for (entry = readdir(dir); entry; entry = readdir(dir)) {
		size_t len = strlen(entry->d_name) + 1;

		if (*n == cap) {
			err = -E2BIG;
			break;
		}
		if (len > pool_size - used) {
			err = -ENOSPC;
			break;
		}
		memcpy(pool + used, entry->d_name, len);
		names[(*n)++] = pool + used;
		used += len;
	}
	closedir(dir);
	return err;
}

int files_probe_create(const char *dir, const char *name)
{
	char path[PROBE_PATH_BYTES];
	int fd;

	if (path_join(path, sizeof(path), dir, name))
		return -ENAMETOOLONG;
	fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
	if (fd < 0)
		return -errno;
	close(fd);
	unlink(path);
	return 0;
}
