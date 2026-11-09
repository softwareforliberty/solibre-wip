#include <errno.h>
#include <stdio.h>

#include <solibre/paths.h>

#include "../core/path.h"
#include "blockdev.h"
#include "files.h"

#define UEVENT_NAME "uevent"
#define NAMES_MAX 64 // block devices and their partitions on one machine
#define POOL_BYTES 1024
#define PATH_BYTES 192
#define UEVENT_BYTES 1024

/*
 * Parses one device's uevent file into *p. Returns 0, or a negative errno
 * when the device isn't a named partition and so is skipped.
 */
static int read_device(const char *dir, const char *name, struct part *p)
{
	char device[PATH_BYTES];
	char file[PATH_BYTES];
	char text[UEVENT_BYTES];
	int err = path_join(device, sizeof(device), dir, name);

	if (!err)
		err = path_join(file, sizeof(file), device, UEVENT_NAME);
	if (err)
		return err;
	if (files_read(file, text, sizeof(text)) < 0)
		return -EIO;
	return partitions_parse_uevent(text, p);
}

int blockdev_scan_dir(const char *dir, struct part *v, size_t cap, size_t *n,
		      char *failed, size_t size)
{
	char pool[POOL_BYTES];
	const char *names[NAMES_MAX];
	size_t count;

	*n = 0;
	int err =
		files_names(dir, pool, sizeof(pool), names, NAMES_MAX, &count);
	for (size_t i = 0; !err && i < count; i++) {
		struct part found;

		if (read_device(dir, names[i], &found))
			continue;
		if (*n == cap)
			err = -E2BIG;
		else
			v[(*n)++] = found;
	}
	if (err)
		snprintf(failed, size, "%s", dir);
	return err;
}

int blockdev_scan(struct part *v, size_t cap, size_t *n)
{
	char dir[PATH_BYTES];
	int err = path_join(dir, sizeof(dir), SOLIBRE_PATH_VIRTUAL_KERNEL,
			    BLOCKDEV_NAME);

	if (err)
		return err;
	return blockdev_scan_dir(dir, v, cap, n, NULL, 0);
}
