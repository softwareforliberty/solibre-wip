/*
 * Consoles: the init messages go to every active console (R21, Definitions).
 * A thin edge over write(2); it doesn't fail.
 */
#ifndef SYS_CONSOLE_H
#define SYS_CONSOLE_H

#include <stddef.h>

#define CONSOLE_MAX 8 // more consoles than any machine has active

struct console {
	int fds[CONSOLE_MAX];
	size_t count;
};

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

#endif /* SYS_CONSOLE_H */
