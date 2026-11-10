/*
 * The console shells (console-shell R25 to R35): the temp folder, the
 * shutdown handling, and the supervisor loop that starts, restarts and
 * reaps the shells and carries out shutdown requests. It reaches Linux only
 * through sys/, so the step tests link it against fake edges.
 */
#ifndef STEPS_CONSOLE_SHELLS_H
#define STEPS_CONSOLE_SHELLS_H

#include "../sys/pid1.h"

/**
 * console_shells_prepare() - Make the temp folder and set up shutdown.
 * @p: The process state.
 *
 * A failure is a boot failure (R25).
 */
void console_shells_prepare(const struct pid1 *p);

/**
 * console_shells_supervise() - Run the supervisor loop.
 * @p: The process state, whose consoles name the shells' terminals.
 *
 * Starts a shell on each console, starts it again when it ends, and reaps
 * every child (R27 to R32).
 *
 * Context: Never returns.
 */
void console_shells_supervise(const struct pid1 *p) __attribute__((noreturn));

#endif /* STEPS_CONSOLE_SHELLS_H */
