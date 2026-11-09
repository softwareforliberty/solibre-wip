#include <errno.h>
#include <stdbool.h>
#include <stdio.h>

#include "path.h"

static bool is_root(const char *path)
{
	return path[0] == '/' && path[1] == '\0';
}

/* Writes the three strings back to back, or fails when they don't fit. */
static int format_checked(char *dst, size_t size, const char *a,
			  const char *b, const char *c)
{
	int n = snprintf(dst, size, "%s%s%s", a, b, c);

	if (n < 0 || (size_t)n >= size)
		return -ENAMETOOLONG;
	return 0;
}

int path_join(char *dst, size_t size, const char *dir, const char *name)
{
	const char separator[2] = { is_root(dir) ? '\0' : '/', '\0' };

	return format_checked(dst, size, dir, separator, name);
}

int path_cat(char *dst, size_t size, const char *prefix, const char *path)
{
	if (is_root(prefix))
		prefix = "";
	return format_checked(dst, size, prefix, path, "");
}
