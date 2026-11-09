#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "mounttab.h"

#define ESCAPE_DIGITS 3 // the kernel writes \040 for a space

/* Cuts the next space-separated field off *cursor, or returns NULL. */
static char *next_field(char **cursor)
{
	char *field = *cursor;
	char *end;

	if (!field)
		return NULL;
	end = strchr(field, ' ');
	if (end) {
		*end = '\0';
		*cursor = end + 1;
	} else {
		*cursor = NULL;
	}
	return field;
}

static bool is_octal(char c)
{
	return c >= '0' && c <= '7';
}

static bool is_escape(const char *s)
{
	return s[0] == '\\' && is_octal(s[1]) && is_octal(s[2]) &&
	       is_octal(s[3]);
}

static int decode_point(char *dst, size_t size, const char *src)
{
	size_t n = 0;

	while (*src != '\0') {
		char c = *src;

		if (is_escape(src)) {
			c = (char)(((src[1] - '0') << 6) |
				   ((src[2] - '0') << 3) | (src[3] - '0'));
			src += ESCAPE_DIGITS;
		}
		if (n + 1 >= size)
			return -EINVAL;
		dst[n++] = c;
		src++;
	}
	dst[n] = '\0';
	return 0;
}

int mounttab_parse(char *line, struct mount_entry *e)
{
	char *cursor = line;
	char *device = next_field(&cursor);
	char *point = next_field(&cursor);
	char *type = next_field(&cursor);
	char *options = next_field(&cursor);

	if (!device || !point || !type || !options)
		return -EINVAL;
	if (strlen(type) >= sizeof(e->type))
		return -EINVAL;
	if (decode_point(e->point, sizeof(e->point), point) != 0)
		return -EINVAL;
	memcpy(e->type, type, strlen(type) + 1);
	options[strcspn(options, ",\n")] = '\0';
	e->read_only = strcmp(options, "ro") == 0;
	return 0;
}
