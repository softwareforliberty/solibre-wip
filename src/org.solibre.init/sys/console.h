/*
 * Consoles: the init messages go to every active console (R21, Definitions).
 * A thin edge over write(2); it doesn't fail.
 */
#ifndef SYS_CONSOLE_H
#define SYS_CONSOLE_H

#include <stdarg.h>
#include <stddef.h>

#define CONSOLE_MAX 8 // more consoles than any machine has active

/**
 * struct console - The active consoles.
 * @fds: The open file descriptors.
 * @count: How many of @fds are in use.
 */
struct console {
	int fds[CONSOLE_MAX];
	size_t count;
};

/**
 * console_init() - Start on fd 1, the console the kernel opened for init.
 * @con: The consoles.
 */
void console_init(struct console *con);

/**
 * console_open_active() - Switch to every active console.
 * @con: The consoles.
 *
 * Opens each console listed in the active consoles file under the kernel
 * mount. Keeps the current consoles when none can be opened.
 */
void console_open_active(struct console *con);

/**
 * console_say() - Write an init message to every console.
 * @con: The consoles.
 * @fmt: printf format of the text. "init: " and a newline are added.
 *
 * The text is cut to fit a fixed buffer. A console that can't be written to
 * is skipped.
 */
void console_say(const struct console *con, const char *fmt, ...)
	__attribute__((format(printf, 2, 3)));

/**
 * console_vsay() - console_say() with a label before the text.
 * @con: The consoles.
 * @label: Put between "init: " and the text, such as "error: ".
 * @fmt: printf format of the text.
 * @args: The arguments of @fmt.
 */
void console_vsay(const struct console *con, const char *label, const char *fmt,
		  va_list args) __attribute__((format(printf, 3, 0)));

#endif /* SYS_CONSOLE_H */
