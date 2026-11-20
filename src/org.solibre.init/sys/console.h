/*
 * Consoles: the init messages go to every active console (R21, Definitions).
 * A thin edge over write(2); it doesn't fail.
 */
#ifndef SYS_CONSOLE_H
#define SYS_CONSOLE_H

#include <stdarg.h>
#include <stddef.h>

#define CONSOLE_MAX 8	       // more consoles than any machine has active
#define CONSOLE_NAME_BYTES 32  // a name such as ttyS0, with room
#define CONSOLE_PATH_BYTES 128 // /virtual/devices/ and a name, with room

/**
 * struct console - The active consoles.
 * @fds: The open file descriptors.
 * @count: How many of @fds are in use.
 * @paths: For each of @fds, the device path it was opened on, empty for the
 * fd the kernel opened.
 * @names: The names R27 keeps from the active consoles file, in file order,
 * whether or not they opened.
 * @named: How many of @names are in use.
 */
struct console {
	int fds[CONSOLE_MAX];
	size_t count;
	char paths[CONSOLE_MAX][CONSOLE_PATH_BYTES];
	char names[CONSOLE_MAX][CONSOLE_NAME_BYTES];
	size_t named;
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
 * console_open_from() - console_open_active() with the folders given.
 * @con: The consoles.
 * @active_file: The path of the active consoles file.
 * @devices: The folder the names in it are relative to.
 *
 * Reads the first CONSOLE_MAX words of the file. A word of
 * CONSOLE_NAME_BYTES or more is skipped and still counts among them (R27);
 * the rest are kept in @con->names and opened, in order, on @devices.
 * Nothing changes when the file can't be read.
 */
void console_open_from(struct console *con, const char *active_file,
		       const char *devices);

/**
 * console_device() - Name the device of a console.
 * @out: Receives the path.
 * @size: Its size.
 * @name: A console's name.
 *
 * Return: 0, or -ENAMETOOLONG.
 */
int console_device(char *out, size_t size, const char *name);

/**
 * console_say() - Write an init message to every console.
 * @con: The consoles.
 * @fmt: printf format of the text. "init: " and a newline are added.
 *
 * The text is cut to fit a fixed buffer. A console that can't be written to
 * is skipped. A console the kernel hung up (the end of a session there hangs
 * up its terminal for every open descriptor) is opened again for the line
 * (R41).
 */
void console_say(const struct console *con, const char *fmt, ...)
	__attribute__((format(printf, 2, 3)));

/**
 * console_log() - Write an init message to the kernel log.
 * @kmsg: The path of the kernel log device.
 * @fmt: printf format of the text. "init: " and a newline are added.
 *
 * One write of one line, so the kernel keeps it whole. A log that can't be
 * opened or written is skipped.
 */
void console_log(const char *kmsg, const char *fmt, ...)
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

/**
 * console_flush_input_from() - Discard the input pending on a console.
 * @devices: The folder of the console devices.
 * @name: The console, such as "tty1".
 *
 * A console that can't be opened is skipped.
 */
void console_flush_input_from(const char *devices, const char *name);

/**
 * console_flush_input() - Discard the input pending on a console (display-core
 * R35), so keys typed into the scene don't reach the shell started there.
 * @name: The console, such as "tty1".
 *
 * Like console_flush_input_from() for the system's console devices.
 */
void console_flush_input(const char *name);

#endif /* SYS_CONSOLE_H */
