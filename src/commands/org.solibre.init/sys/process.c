#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <signal.h>
#include <stdbool.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>

#include "process.h"

#define FIRST_FREE_FD 3	      // the fds above the console's 0 to 2
#define CHILD_FAIL_STATUS 127 // the shell convention for "could not run"
#define FIRST_SIGNAL 1	      // signal numbers start at 1
#define FD_LIMIT 1024	      // the child closes the fds from 3 up to this

/*
 * The child's code never writes its coverage counters: it ends in execve or
 * _exit. test_process.c checks its effects instead.
 */
/* GCOVR_EXCL_START */
/*
 * The analyzer counts the result of dup2() as a new descriptor that
 * child_run() leaks; it is fd 0, 1 or 2 and the child execs.
 */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wanalyzer-fd-leak"
#endif

/* Reports a failure of the child to the parent and ends the child. */
static void child_fail(int pipe_fd, int err)
{
	int value = err;
	ssize_t sent = write(pipe_fd, &value, sizeof(value));

	(void)sent; // the parent sees the pipe close either way
	_exit(CHILD_FAIL_STATUS);
}

/* Ends the child with the errno of a failed step. */
static void child_must(int result, int pipe_fd)
{
	if (result < 0)
		child_fail(pipe_fd, errno);
}

static void reset_signals(void)
{
	sigset_t none;

	for (int sig = FIRST_SIGNAL; sig < NSIG; sig++)
		signal(sig, SIG_DFL); // SIGKILL and SIGSTOP refuse, harmlessly
	sigemptyset(&none);
	sigprocmask(SIG_SETMASK, &none, NULL);
}

/* Makes the device fds 0 to 2, and the controlling terminal on a terminal. */
static void attach_device(const struct process_start *start, int pipe_fd)
{
	int fd = open(start->device, O_RDWR | O_NOCTTY);

	child_must(fd, pipe_fd);
	if (start->session == PROCESS_ON_TERMINAL)
		child_must(ioctl(fd, TIOCSCTTY, 1), pipe_fd);
	for (int target = 0; target < FIRST_FREE_FD; target++)
		child_must(dup2(fd, target), pipe_fd);
	if (fd >= FIRST_FREE_FD)
		close(fd);
}

static void close_other_fds(int pipe_fd)
{
	for (int fd = FIRST_FREE_FD; fd < FD_LIMIT; fd++) {
		if (fd != pipe_fd)
			close(fd);
	}
}

/* The child: everything between fork and execve. Never returns. */
static void child_run(const struct process_start *start, int pipe_fd)
{
	reset_signals();
	child_must(setsid(), pipe_fd);
	attach_device(start, pipe_fd);
	close_other_fds(pipe_fd);
	child_must(setgroups(0, NULL), pipe_fd);
	child_must(setgid(start->gid), pipe_fd);
	child_must(setuid(start->uid), pipe_fd);
	child_must(chdir(start->dir), pipe_fd);
	umask(start->umask);
	execve(start->program, start->argv, start->envp);
	child_fail(pipe_fd, errno);
}

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif
/* GCOVR_EXCL_STOP */

/* Moves a pipe end to an fd from FIRST_FREE_FD up, close-on-exec. */
static int move_up(int fd)
{
	return fcntl(fd, F_DUPFD_CLOEXEC, FIRST_FREE_FD);
}

/*
 * Makes the pipe the child reports through, both ends close-on-exec and on
 * fds from FIRST_FREE_FD up, so neither can be one of the fds 0 to 2 that
 * the child makes the console.
 *
 * Return: 0, or -EMFILE (the one way moving an end up can fail) with no pipe
 * left open.
 */
static int make_pipe(int ends[2])
{
	int raw[2];
	bool moved;

	if (pipe(raw) < 0)
		return -errno;
	ends[0] = move_up(raw[0]);
	ends[1] = ends[0] < 0 ? -1 : move_up(raw[1]);
	moved = ends[1] >= 0;
	if (!moved && ends[0] >= 0)
		close(ends[0]);
	close(raw[0]);
	close(raw[1]);
	return moved ? 0 : -EMFILE;
}

/* Reads the child's errno from the pipe; 0 when the pipe closed empty. */
static int read_child_error(int pipe_fd)
{
	int value = 0;
	ssize_t got;

	do {
		got = read(pipe_fd, &value, sizeof(value));
	} while (got < 0 && errno == EINTR);
	return got == (ssize_t)sizeof(value) ? value : 0;
}

static void reap_child(pid_t child)
{
	while (waitpid(child, NULL, 0) < 0 && errno == EINTR)
		;
}

int process_spawn(const struct process_start *start, pid_t *pid)
{
	int ends[2];
	pid_t child;
	int err = make_pipe(ends);

	if (err)
		return err;
	child = fork();
	if (child < 0) {
		err = errno;
		close(ends[0]);
		close(ends[1]);
		return -err;
	}
	if (child == 0) {
		close(ends[0]);
		child_run(start, ends[1]);
	}
	close(ends[1]);
	err = read_child_error(ends[0]);
	close(ends[0]);
	if (err) {
		reap_child(child);
		return -err;
	}
	*pid = child;
	return 0;
}

int process_reap_signal(pid_t *pid, int *signal)
{
	int status = 0;
	pid_t got = waitpid(-1, &status, WNOHANG);

	if (got > 0) {
		*pid = got;
		*signal = WIFSIGNALED(status) ? WTERMSIG(status) : 0;
		return 1;
	}
	return got == 0 ? 0 : -errno;
}

int process_reap(pid_t *pid)
{
	int signal = 0;

	return process_reap_signal(pid, &signal);
}
