/*
 * Console names: the device a shell runs on (R27) and its TERM (R28). Pure.
 */
#ifndef CORE_TTYS_H
#define CORE_TTYS_H

/**
 * ttys_shell_name() - Name the console a shell runs on.
 * @console: A name from the active consoles file.
 *
 * Return: "tty1" for "tty0", which is only the current VT, and @console
 * otherwise.
 */
const char *ttys_shell_name(const char *console);

/**
 * ttys_term() - Pick the TERM of a console.
 * @console: A console name.
 *
 * Return: "linux" for "tty" followed only by digits, "vt100" otherwise.
 */
const char *ttys_term(const char *console);

#endif /* CORE_TTYS_H */
