#include <errno.h>
#include <stdbool.h>

#include "words.h"

bool words_is_space(char c)
{
	return c == ' ' || c == '\t' || c == '\n';
}

int words_split(char *text, const char **out, size_t cap, size_t *n)
{
	char *p = text;

	*n = 0;
	for (;;) {
		while (words_is_space(*p))
			p++;
		if (!*p)
			return 0;
		if (*n == cap)
			return -E2BIG;
		out[(*n)++] = p;
		while (*p && !words_is_space(*p))
			p++;
		if (*p)
			*p++ = '\0';
	}
}
