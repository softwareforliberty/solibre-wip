/*
 * PID 1: what init shares with its steps, and the boot failure, which is
 * defined here and nowhere else. A thin edge over the console and reboot(2).
 */
#ifndef SYS_PID1_H
#define SYS_PID1_H

#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>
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
 * pid1_finish() - Power off when asked to, or idle forever.
 * @p: The process state.
 *
 * Powers the machine off when @p->poweroff is set, and otherwise idles. As
 * PID 1, init never exits. Only a boot failure or the power-off command line
 * (console-shell R26) calls it; after the console shells start, init's
 * supervisor owns the rest.
 *
 * Context: Never returns.
 */
void pid1_finish(const struct pid1 *p) __attribute__((noreturn));

/**
 * pid1_power() - Sync, then stop the machine.
 * @command: A reboot(2) command: RB_POWER_OFF, RB_AUTOBOOT or
 * RB_HALT_SYSTEM.
 *
 * The only caller of sync and reboot.
 *
 * Return: Only when reboot(2) fails, the negative errno.
 */
int pid1_power(int command);

/**
 * pid1_signal_others() - Signal every process but init.
 * @sig: The signal.
 *
 * The only caller of kill.
 *
 * Return: 0, or a negative errno.
 */
int pid1_signal_others(int sig);

/**
 * pid1_signal() - Send a signal to one process (display-core R35).
 * @pid: The process.
 * @sig: The signal.
 *
 * Return: 0, or a negative errno.
 */
int pid1_signal(pid_t pid, int sig);

/**
 * pid1_end_uids() - End every live process of some users (scene-workers R52,
 * R53).
 * @uids: The real uids.
 * @n: How many.
 *
 * One round: SIGKILL to each process in the virtual processes folder whose
 * real uid is listed and which is no zombie, through a pidfd, so the process
 * signalled is the one whose uid was read. The only caller of
 * pidfd_send_signal.
 *
 * Return: How many such processes are still alive after the round. A zombie
 * counts as gone: init reaps its own children.
 */
int pid1_end_uids(const uid_t *uids, size_t n);

/**
 * pid1_disable_cad() - Make Ctrl-Alt-Del send init SIGINT, not restart the
 * machine (display-core R59).
 *
 * Return: 0, or a negative errno.
 */
int pid1_disable_cad(void);

/**
 * pid1_console_level() - Set which kernel messages reach the consoles.
 * @level: The console log level: messages more urgent than it are printed.
 *
 * The only caller of klogctl. The kernel log keeps every message.
 *
 * Return: 0, or a negative errno.
 */
int pid1_console_level(int level);

/**
 * pid1_idle() - Idle forever, reaping nothing.
 *
 * Context: Never returns.
 */
void pid1_idle(void) __attribute__((noreturn));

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
