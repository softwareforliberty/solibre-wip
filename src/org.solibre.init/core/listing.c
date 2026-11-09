#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "listing.h"

static bool is_dot_entry(const char *name)
{
	return strcmp(name, ".") == 0 || strcmp(name, "..") == 0;
}

/* An insertion sort: the names are few and need no allocation. */
static void sort_names(const char **names, size_t n)
{
	for (size_t i = 1; i < n; i++) {
		const char *key = names[i];
		size_t j = i;

		while (j > 0 && strcmp(names[j - 1], key) > 0) {
			names[j] = names[j - 1];
			j--;
		}
		names[j] = key;
	}
}

int listing_line(char *out, size_t size, const char *dir, const char **names,
		 size_t n)
{
	int written = snprintf(out, size, "%s contains:", dir);
	size_t pos;

	if (written < 0 || (size_t)written >= size)
		return -ENAMETOOLONG;
	pos = (size_t)written;
	sort_names(names, n);
	for (size_t i = 0; i < n; i++) {
		if (is_dot_entry(names[i]))
			continue;
		written = snprintf(out + pos, size - pos, " %s", names[i]);
		if (written < 0 || (size_t)written >= size - pos)
			return -ENAMETOOLONG;
		pos += (size_t)written;
	}
	return 0;
}
