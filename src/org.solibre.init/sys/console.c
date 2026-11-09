#include <stdarg.h>
#include <stdio.h>
#include <unistd.h>

#include "console.h"

#define TEXT_BYTES 512 // the longest init message
#define PREFIX_BYTES 16

void console_say(const struct console *con, const char *fmt, ...)
{
	char text[TEXT_BYTES];
	char line[PREFIX_BYTES + TEXT_BYTES];
	va_list args;
	int len;

	va_start(args, fmt);
	// The callers' formats are literals, checked by the format attribute.
	vsnprintf(text, sizeof(text), fmt, args); // Flawfinder: ignore
	va_end(args);
	len = snprintf(line, sizeof(line), "init: %s\n", text);
	if (len < 0)
		return;
	for (size_t i = 0; i < con->count; i++) {
		if (write(con->fds[i], line, (size_t)len) < 0)
			continue; // another console may still work
	}
}
