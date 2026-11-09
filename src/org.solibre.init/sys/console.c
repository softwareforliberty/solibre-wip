#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <unistd.h>

#include <solibre/paths.h>

#include "../core/path.h"
#include "../core/words.h"
#include "console.h"
#include "files.h"

#define TEXT_BYTES 512 // the longest init message
#define PREFIX_BYTES 16
#define PATH_BYTES 128
#define ACTIVE_FILE "class/tty/console/active" // under the kernel mount
#define ACTIVE_BYTES 512 // room for the names of CONSOLE_MAX consoles

void console_init(struct console *con)
{
	con->fds[0] = 1;
	con->count = 1;
}

static int open_console(const char *name)
{
	char path[PATH_BYTES];

	if (path_join(path, sizeof(path), SOLIBRE_PATH_VIRTUAL_DEVICES, name))
		return -1;
	return open(path, O_WRONLY | O_NOCTTY | O_CLOEXEC);
}

void console_open_active(struct console *con)
{
	char path[PATH_BYTES];
	char text[ACTIVE_BYTES];
	const char *names[CONSOLE_MAX];
	size_t n = 0;
	size_t opened = 0;

	if (path_join(path, sizeof(path), SOLIBRE_PATH_VIRTUAL_KERNEL,
		      ACTIVE_FILE))
		return;
	if (files_read(path, text, sizeof(text)) < 0)
		return;
	words_split(text, names, CONSOLE_MAX, &n);
	for (size_t i = 0; i < n; i++) {
		int fd = open_console(names[i]);

		if (fd >= 0)
			con->fds[opened++] = fd;
	}
	if (opened > 0)
		con->count = opened;
}

void console_vsay(const struct console *con, const char *label, const char *fmt,
		  va_list args)
{
	char text[TEXT_BYTES];
	char line[PREFIX_BYTES + TEXT_BYTES];

	/* The callers' formats are literals, checked by the attribute. */
	vsnprintf(text, sizeof(text), fmt, args); // Flawfinder: ignore
	int len = snprintf(line, sizeof(line), "init: %s%s\n", label, text);
	if (len < 0)
		return;
	for (size_t i = 0; i < con->count; i++) {
		if (write(con->fds[i], line, (size_t)len) < 0)
			continue; // another console may still work
	}
}

void console_say(const struct console *con, const char *fmt, ...)
{
	va_list args;

	va_start(args, fmt);
	console_vsay(con, "", fmt, args);
	va_end(args);
}
