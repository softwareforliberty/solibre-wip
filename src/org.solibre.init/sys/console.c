#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

#include <solibre/paths.h>

#include "../core/path.h"
#include "../core/words.h"
#include "console.h"
#include "files.h"

#define TEXT_BYTES 512 // the longest init message
#define PREFIX_BYTES 16
#define ACTIVE_FILE "class/tty/console/active" // under the kernel mount
#define ACTIVE_BYTES 512 // room for the names of CONSOLE_MAX consoles

void console_init(struct console *con)
{
	con->fds[0] = 1;
	con->count = 1;
	con->paths[0][0] = '\0';
	con->named = 0;
}

int console_device(char *out, size_t size, const char *name)
{
	return path_join(out, size, SOLIBRE_PATH_VIRTUAL_DEVICES, name);
}

static int open_path(const char *path)
{
	return open(path, O_WRONLY | O_NOCTTY | O_CLOEXEC);
}

/* Opens the console of a kept name, recording its path after the last. */
static void open_one(struct console *con, const char *devices, const char *name,
		     size_t *opened)
{
	char path[CONSOLE_PATH_BYTES];
	int fd;

	if (path_join(path, sizeof(path), devices, name))
		return;
	fd = open_path(path);
	if (fd < 0)
		return;
	memcpy(con->paths[*opened], path, sizeof(path));
	con->fds[(*opened)++] = fd;
}

void console_open_from(struct console *con, const char *active_file,
		       const char *devices)
{
	char text[ACTIVE_BYTES];
	const char *words[CONSOLE_MAX];
	size_t n = 0;
	size_t opened = 0;

	if (files_read(active_file, text, sizeof(text)) < 0)
		return;
	words_split(text, words, CONSOLE_MAX, &n);
	con->named = 0;
	for (size_t i = 0; i < n; i++) {
		size_t bytes = strlen(words[i]) + 1;

		if (bytes > CONSOLE_NAME_BYTES)
			continue;
		memcpy(con->names[con->named++], words[i], bytes);
		open_one(con, devices, words[i], &opened);
	}
	if (opened > 0)
		con->count = opened;
}

void console_open_active(struct console *con)
{
	char path[CONSOLE_PATH_BYTES];

	if (path_join(path, sizeof(path), SOLIBRE_PATH_VIRTUAL_KERNEL,
		      ACTIVE_FILE))
		return;
	console_open_from(con, path, SOLIBRE_PATH_VIRTUAL_DEVICES);
}

/*
 * Writes a line to a console again after its descriptor failed, through a
 * descriptor of its own: EIO means the kernel hung the terminal up (R41).
 * Any other error, a console with no path and one that can't be opened again
 * are skipped; another console may still work.
 */
static void say_again(const struct console *con, size_t i, const char *line,
		      size_t len)
{
	ssize_t sent;
	int fd;

	if (errno != EIO || !con->paths[i][0])
		return;
	fd = open_path(con->paths[i]);
	if (fd < 0)
		return;
	sent = write(fd, line, len);
	(void)sent; // a failed repeat leaves nothing more to try
	close(fd);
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
			say_again(con, i, line, (size_t)len);
	}
}

void console_say(const struct console *con, const char *fmt, ...)
{
	va_list args;

	va_start(args, fmt);
	console_vsay(con, "", fmt, args);
	va_end(args);
}

void console_log(const char *kmsg, const char *fmt, ...)
{
	char text[TEXT_BYTES];
	char line[PREFIX_BYTES + TEXT_BYTES];
	va_list args;
	ssize_t sent;
	int len;
	int fd;

	va_start(args, fmt);
	/* The callers' formats are literals, checked by the attribute. */
	vsnprintf(text, sizeof(text), fmt, args); // Flawfinder: ignore
	va_end(args);
	len = snprintf(line, sizeof(line), "init: %s\n", text);
	if (len < 0)
		return;
	fd = open_path(kmsg);
	if (fd < 0)
		return;
	sent = write(fd, line, (size_t)len);
	(void)sent; // a log that can't be written leaves nothing more to try
	close(fd);
}

void console_flush_input_from(const char *devices, const char *name)
{
	char path[CONSOLE_PATH_BYTES];
	int fd;

	if (path_join(path, sizeof(path), devices, name))
		return;
	fd = open(path, O_RDONLY | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
	if (fd < 0)
		return;
	tcflush(fd, TCIFLUSH);
	close(fd);
}

void console_flush_input(const char *name)
{
	console_flush_input_from(SOLIBRE_PATH_VIRTUAL_DEVICES, name);
}
