/*
 * Processes: starting a program on a terminal as a session leader, and
 * reaping children (R28, R29, R32). A thin edge over fork(2), setsid(2) and
 * waitpid(2); it signals and stops nothing (only pid1.c may).
 */
#ifndef SYS_PROCESS_H
#define SYS_PROCESS_H

#include <sys/stat.h>
#include <sys/types.h>

/**
 * struct process_start - A program to start on a terminal.
 * @tty: The terminal's device, opened read-write as fds 0, 1 and 2.
 * @program: The program's path.
 * @argv: Its arguments, ending in NULL.
 * @envp: Its whole environment, ending in NULL.
 * @dir: Its working folder.
 * @umask: Its umask.
 */
struct process_start {
	const char *tty;
	const char *program;
	char *const *argv;
	char *const *envp;
	const char *dir;
	mode_t umask;
};

/**
 * process_spawn() - Start a program as a session leader on a terminal.
 * @start: What to start.
 * @pid: Receives the child's pid on success.
 *
 * The child leaves every signal at its default action and unblocked, makes
 * a new session, takes the terminal as its controlling terminal even from
 * another session, makes it fds 0 to 2, drops its groups and every other
 * fd, and executes the program. Whatever fails before the program runs is
 * reported here, with the child reaped.
 *
 * Return: 0, or the negative errno of the step that failed.
 */
int process_spawn(const struct process_start *start, pid_t *pid);

/**
 * process_reap() - Reap one child that has ended.
 * @pid: Receives its pid when one was reaped.
 *
 * Return: 1 when a child was reaped, 0 when none has ended, or -ECHILD when
 * there are no children.
 */
int process_reap(pid_t *pid);

#endif /* SYS_PROCESS_H */
