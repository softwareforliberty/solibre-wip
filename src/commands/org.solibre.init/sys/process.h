/*
 * Processes: starting a program as a session leader under an identity, on a
 * terminal or as a service, and reaping children (console-shell R28, R29,
 * R32; process-identities R4 to R7, R25). A thin edge over fork(2),
 * setsid(2), setuid(2) and waitpid(2); it signals and stops nothing (only
 * pid1.c may).
 */
#ifndef SYS_PROCESS_H
#define SYS_PROCESS_H

#include <sys/stat.h>
#include <sys/types.h>

/**
 * enum process_session - What the device is to the program.
 * @PROCESS_ON_TERMINAL: The device becomes its controlling terminal.
 * @PROCESS_AS_SERVICE: It takes no controlling terminal.
 */
enum process_session {
	PROCESS_ON_TERMINAL,
	PROCESS_AS_SERVICE,
};

/**
 * struct process_start - A program to start under an identity.
 * @device: The device, opened read-write as fds 0, 1 and 2.
 * @session: Whether the device becomes the controlling terminal.
 * @program: The program's path.
 * @argv: Its arguments, ending in NULL.
 * @envp: Its whole environment, ending in NULL.
 * @dir: Its working folder.
 * @umask: Its umask.
 * @uid: Its real, effective, saved and filesystem user id.
 * @gid: Its group ids; it keeps no supplementary groups.
 */
struct process_start {
	const char *device;
	enum process_session session;
	const char *program;
	char *const *argv;
	char *const *envp;
	const char *dir;
	mode_t umask;
	uid_t uid;
	gid_t gid;
};

/**
 * process_spawn() - Start a program as a session leader under an identity.
 * @start: What to start.
 * @pid: Receives the child's pid on success.
 *
 * The child leaves every signal at its default action and unblocked, makes
 * a new session, makes the device fds 0 to 2 (the controlling terminal too,
 * even from another session, for PROCESS_ON_TERMINAL), closes every other
 * fd, drops its supplementary groups, sets its gid then its uid, enters the
 * working folder and executes the program. The caller's own ids stay as
 * they were. Whatever fails before the program runs is reported here, with
 * the child reaped.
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

/**
 * process_reap_signal() - process_reap() that also says how the child ended.
 * @pid: Receives its pid when one was reaped.
 * @signal: Receives the signal that ended it, or 0 when it exited; unchanged
 * when no child was reaped.
 *
 * Return: As process_reap().
 */
int process_reap_signal(pid_t *pid, int *signal);

#endif /* SYS_PROCESS_H */
