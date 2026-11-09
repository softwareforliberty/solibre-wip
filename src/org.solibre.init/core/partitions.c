#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "partitions.h"

enum part_result partitions_find(const struct part *v, size_t n,
				 const char *name, size_t *index)
{
	size_t found = 0;
	size_t count = 0;

	for (size_t i = 0; i < n; i++) {
		if (strcmp(v[i].name, name) != 0)
			continue;
		if (count == 0)
			found = i;
		count++;
	}
	if (count == 0)
		return PART_MISSING;
	if (count > 1)
		return PART_DUPLICATE;
	*index = found;
	return PART_FOUND;
}

int partitions_list(const struct part *v, size_t n, const char *name,
		    char *out, size_t size)
{
	size_t pos = 0;

	if (size == 0)
		return -ENAMETOOLONG;
	out[0] = '\0';
	for (size_t i = 0; i < n; i++) {
		const char *separator = pos > 0 ? ", " : "";
		int written;

		if (strcmp(v[i].name, name) != 0)
			continue;
		written = snprintf(out + pos, size - pos, "%s%s", separator,
				   v[i].dev);
		if (written < 0 || (size_t)written >= size - pos)
			return -ENAMETOOLONG;
		pos += (size_t)written;
	}
	return 0;
}

/* Copies the value of the line that starts with key into dst. */
static int take_line(const char *text, const char *key, char *dst,
		     size_t size)
{
	size_t key_len = strlen(key);
	const char *line = text;

	while (*line != '\0') {
		const char *end = strchr(line, '\n');
		size_t len = end ? (size_t)(end - line) : strlen(line);

		if (len >= key_len && strncmp(line, key, key_len) == 0) {
			len -= key_len;
			if (len >= size)
				return -ENAMETOOLONG;
			memcpy(dst, line + key_len, len);
			dst[len] = '\0';
			return 0;
		}
		if (!end)
			break;
		line = end + 1;
	}
	return -ENOENT;
}

int partitions_parse_uevent(const char *text, struct part *p)
{
	int err = take_line(text, "DEVNAME=", p->dev, sizeof(p->dev));

	if (err)
		return err;
	return take_line(text, "PARTNAME=", p->name, sizeof(p->name));
}
