/*
 * The console shells (console-shell R25 to R35, R42): the temp folder, the
 * shutdown handling, the console log level, and the supervisor loop that
 * starts, restarts and reaps the shells and carries out shutdown requests. It
 * reaches Linux only through sys/, so the step tests link it against fake
 * edges.
 */
#ifndef STEPS_CONSOLE_SHELLS_H
#define STEPS_CONSOLE_SHELLS_H

#include "../sys/pid1.h"

/**
 * console_shells_prepare() - Get the consoles ready for the shells.
 * @p: The process state.
 *
 * Makes the temp folder and sets up shutdown, where a failure is a boot
 * failure (R25), then lowers the console log level, where a failure is only
 * reported (R42).
 */
void console_shells_prepare(const struct pid1 *p);

/**
 * console_shells_supervise() - Run the supervisor loop.
 * @p: The process state, whose consoles name the shells' terminals.
 * @edition: The edition id, which the services that take it are given.
 *
 * Starts a shell on each console, starts it again when it ends, runs the
 * services (R56, R57), and reaps every child (R27 to R32).
 *
 * Context: Never returns.
 */
void console_shells_supervise(const struct pid1 *p, const char *edition)
	__attribute__((noreturn));

#endif /* STEPS_CONSOLE_SHELLS_H */
