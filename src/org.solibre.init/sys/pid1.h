/*
 * PID 1: what init shares with its steps, and the boot failure, which is
 * defined here and nowhere else. A thin edge over the console and reboot(2).
 */
#ifndef SYS_PID1_H
#define SYS_PID1_H

#include <stdbool.h>
#include <sys/utsname.h>

#include "console.h"

/**
 * struct pid1 - What init shares with its steps.
 * @con: The consoles.
 * @poweroff: Whether the kernel passed the bare word poweroff.
 */
struct pid1 {
	struct console con;
	bool poweroff;
};

/**
 * pid1_fail() - Report a boot failure and finish.
 * @p: The process state.
 * @fmt: printf format of the message. "init: error: " is added.
 *
 * Context: Never returns.
 */
void pid1_fail(const struct pid1 *p, const char *fmt, ...)
	__attribute__((format(printf, 2, 3), noreturn));

/**
 * pid1_finish() - Power off, or idle forever.
 * @p: The process state.
 *
 * Syncs and powers the machine off when @p->poweroff is set, and otherwise
 * idles. As PID 1, init never exits.
 *
 * Context: Never returns.
 */
void pid1_finish(const struct pid1 *p) __attribute__((noreturn));

/**
 * pid1_uname() - Name the running kernel.
 * @u: Receives the release and machine.
 *
 * Return: 0, or a negative errno.
 */
int pid1_uname(struct utsname *u);

/**
 * pid1_exec() - Replace the process with a program.
 * @path: The program.
 * @argv: Its arguments, ending in NULL.
 *
 * Return: Only on failure, the negative errno.
 */
int pid1_exec(const char *path, char *const argv[]);

/**
 * pid1_sleep_ms() - Wait.
 * @ms: Milliseconds.
 *
 * The wait between the scans for the partitions (R24), here so the steps
 * make no system call themselves and the step tests wait for nothing.
 */
void pid1_sleep_ms(unsigned int ms);

#endif /* SYS_PID1_H */
