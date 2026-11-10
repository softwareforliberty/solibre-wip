/* Covers: console-shell R28, R29, R32 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <limits.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../../../src/org.solibre.init/sys/process.h"
#include "../check.h"
#include "pty.h"

#define CHILD_FLAG "--child-report"
#define END_MARK "END\n"
#define OUT_BYTES 8192
#define FD_SCAN 1100
#define FD_LIMIT 1024
#define LEAK_LOW 3
#define LEAK_MID 100
#define MAX_FDS_OPEN 64
#define TIMER_US 50
#define SPAWNS_UNDER_TIMER 20

static char self[PATH_MAX]; // this program, which the tests start

/*
 * The program the tests start: with CHILD_FLAG it reports what it was
 * started with, one `key=value` line each, and ends with END_MARK.
 */
static void print_open_fds(void)
{
	printf("fds=");
	for (int fd = 0; fd < FD_SCAN; fd++) {
		if (fcntl(fd, F_GETFD) >= 0)
			printf("%d ", fd);
	}
	printf("\n");
}

static void print_signals(void)
{
	sigset_t blocked;
	char held[256] = "";
	char ignored[256] = "";

	sigprocmask(SIG_BLOCK, NULL, &blocked);
	for (int sig = 1; sig < NSIG; sig++) {
		struct sigaction act;

		if (sigismember(&blocked, sig) == 1)
			snprintf(held + strlen(held),
				 sizeof(held) - strlen(held), "%d ", sig);
		if (!sigaction(sig, NULL, &act) && act.sa_handler == SIG_IGN)
			snprintf(ignored + strlen(ignored),
				 sizeof(ignored) - strlen(ignored), "%d ", sig);
	}
	printf("blocked=%s\nignored=%s\n", held, ignored);
}

static void print_terminal(void)
{
	char cwd[PATH_MAX];
	mode_t mask = umask(0);

	printf("leader=%d\n", getsid(0) == getpid());
	printf("ctty=%d\n", tcgetsid(0) == getsid(0));
	for (int fd = 0; fd < 3; fd++) {
		printf("tty%d=%s\nrw%d=%d\n", fd, ttyname(fd), fd,
		       (fcntl(fd, F_GETFL) & O_ACCMODE) == O_RDWR);
	}
	printf("umask=%04o\n", (unsigned)mask);
	printf("cwd=%s\n", getcwd(cwd, sizeof(cwd)));
	printf("ids=%d %d %d\n", (int)getuid(), (int)getgid(),
	       getgroups(0, NULL));
}

extern char **environ;

static int child_report(int argc, char **argv)
{
	print_open_fds();
	print_signals();
	print_terminal();
	for (char **e = environ; *e; e++)
		printf("env=%s\n", *e);
	for (int i = 0; i < argc; i++)
		printf("arg=%s\n", argv[i]);
	fputs(END_MARK, stdout);
	return 0;
}

/* Whether out holds line as a whole line. */
static bool has_line(const char *out, const char *line)
{
	char pattern[PATH_MAX + 16];

	snprintf(pattern, sizeof(pattern), "\n%s\n", line);
	if (!strncmp(out, line, strlen(line)) && out[strlen(line)] == '\n')
		return true;
	return strstr(out, pattern) != NULL;
}

static int count_open_fds(void)
{
	int open_fds = 0;

	for (int fd = 0; fd < MAX_FDS_OPEN; fd++)
		open_fds += fcntl(fd, F_GETFD) >= 0;
	return open_fds;
}

static void wait_for(pid_t pid)
{
	int status;

	CHECK(waitpid(pid, &status, 0) == pid);
	CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

/* A start of this program on a terminal, to report. */
struct report {
	char *argv[3];
	char *envp[3];
	struct process_start start;
};

static void report_on(struct report *r, const char *tty)
{
	r->argv[0] = self;
	r->argv[1] = (char *)CHILD_FLAG;
	r->argv[2] = NULL;
	r->envp[0] = (char *)"GREETING=hello";
	r->envp[1] = (char *)"EMPTY=";
	r->envp[2] = NULL;
	r->start =
		(struct process_start){ tty, self, r->argv, r->envp, "/", 022 };
}

static void starts_a_clean_session_leader_on_the_terminal(void)
{
	struct pty pty;
	struct report r;
	char out[OUT_BYTES];
	char want[PATH_MAX + 16];
	sigset_t block;
	pid_t pid = 0;
	int null = open("/dev/null", O_RDONLY);
	gid_t extra[] = { 1, 2 };

	/* What the parent holds must not reach the program. */
	CHECK(null == LEAK_LOW);
	pty_open(&pty);
	report_on(&r, pty.path);
	CHECK(fcntl(null, F_DUPFD, LEAK_MID) == LEAK_MID);
	CHECK(fcntl(null, F_DUPFD, FD_LIMIT) == FD_LIMIT);
	CHECK(fcntl(null, F_DUPFD, FD_LIMIT + 1) == FD_LIMIT + 1);
	signal(SIGUSR1, SIG_IGN);
	sigemptyset(&block);
	sigaddset(&block, SIGUSR2);
	sigprocmask(SIG_BLOCK, &block, NULL);
	CHECK(setgroups(2, extra) == 0);

	errno = EINTR; // a stale errno doesn't make the spawn wait again
	CHECK(process_spawn(&r.start, &pid) == 0);
	pty_read_until(&pty, out, sizeof(out), END_MARK);
	wait_for(pid);

	sigprocmask(SIG_UNBLOCK, &block, NULL);
	signal(SIGUSR1, SIG_DFL);
	CHECK(setgroups(0, NULL) == 0);
	close(LEAK_MID);
	close(FD_LIMIT);
	close(FD_LIMIT + 1);
	close(null);
	pty_close(&pty);

	CHECK(pid > 0);
	/* Only fds 0 to 2 and the ones from 1024 on, which the program may
	 * keep, are open. A handler is reset by execve itself, so what shows
	 * the program's signals are clean is that none is ignored or blocked. */
	CHECK(has_line(out, "fds=0 1 2 1024 1025 "));
	CHECK(has_line(out, "blocked="));
	CHECK(has_line(out, "ignored="));
	CHECK(has_line(out, "leader=1"));
	CHECK(has_line(out, "ctty=1"));
	for (int fd = 0; fd < 3; fd++) {
		snprintf(want, sizeof(want), "tty%d=%s", fd, pty.path);
		CHECK(has_line(out, want));
		snprintf(want, sizeof(want), "rw%d=1", fd);
		CHECK(has_line(out, want));
	}
	CHECK(has_line(out, "umask=0022"));
	CHECK(has_line(out, "cwd=/"));
	snprintf(want, sizeof(want), "ids=%d %d 0", (int)getuid(),
		 (int)getgid());
	CHECK(has_line(out, want));
	CHECK(has_line(out, "env=GREETING=hello"));
	CHECK(has_line(out, "env=EMPTY="));
	CHECK(!strstr(out, "env=PATH"));
	snprintf(want, sizeof(want), "arg=%s", self);
	CHECK(has_line(out, want));
	CHECK(has_line(out, "arg=" CHILD_FLAG));
}

static void saves_and_closes_the_standard_fds(int saved[3])
{
	for (int fd = 0; fd < 3; fd++) {
		saved[fd] = fcntl(fd, F_DUPFD, LEAK_MID);
		CHECK(saved[fd] >= LEAK_MID);
	}
	for (int fd = 0; fd < 3; fd++)
		close(fd);
}

static void restores_the_standard_fds(const int saved[3])
{
	for (int fd = 0; fd < 3; fd++) {
		CHECK(fcntl(saved[fd], F_DUPFD, 0) == fd);
		close(saved[fd]);
	}
}

static void starts_a_program_while_the_parents_fds_0_to_2_are_closed(void)
{
	struct pty pty;
	struct pty other;
	struct report r;
	char out[OUT_BYTES];
	int saved[3];
	pid_t pid = 0;
	int rc;
	int missing_rc;
	struct process_start missing;

	pty_open(&pty);
	pty_open(&other);
	report_on(&r, pty.path);
	missing = r.start;
	missing.tty = other.path;
	missing.program = "/missing/program";

	saves_and_closes_the_standard_fds(saved);
	rc = process_spawn(&r.start, &pid);
	missing_rc = process_spawn(&missing, &(pid_t){ 0 });
	restores_the_standard_fds(saved);

	CHECK(rc == 0);
	/* A failure still reaches the parent: its pipe isn't on fd 0 to 2. */
	CHECK(missing_rc == -ENOENT);
	pty_read_until(&pty, out, sizeof(out), END_MARK);
	wait_for(pid);
	CHECK(has_line(out, "fds=0 1 2 "));
	CHECK(has_line(out, "leader=1"));
	pty_close(&pty);
	pty_close(&other);
}

/*
 * Starts the report program with one thing changed and checks that the
 * spawn fails with err and the child is reaped. A NULL tty is a terminal of
 * its own, since a session leader's end hangs its terminal up.
 */
static void fails_with_the_child_reaped(const char *tty, const char *program,
					const char *dir, int err)
{
	struct pty pty;
	struct report r;
	pid_t other = 0;
	pid_t pid = 77;

	pty_open(&pty);
	report_on(&r, tty ? tty : pty.path);
	r.start.program = program;
	r.start.dir = dir;
	CHECK(process_spawn(&r.start, &pid) == -err);
	CHECK(pid == 77);
	CHECK(process_reap(&other) == -ECHILD);
	pty_close(&pty);
}

static void keeps_fd_2_when_the_terminal_opens_on_it(void)
{
	struct pty pty;
	struct report r;
	char out[OUT_BYTES];
	int saved;
	pid_t pid = 0;
	int rc;

	pty_open(&pty);
	report_on(&r, pty.path);
	saved = fcntl(2, F_DUPFD, LEAK_MID);
	close(2);
	rc = process_spawn(&r.start, &pid);
	CHECK(fcntl(saved, F_DUPFD, 2) == 2);
	close(saved);

	CHECK(rc == 0);
	pty_read_until(&pty, out, sizeof(out), END_MARK);
	wait_for(pid);
	CHECK(has_line(out, "fds=0 1 2 "));
	pty_close(&pty);
}

static void reports_a_missing_program_a_bad_terminal_and_a_missing_folder(void)
{
	fails_with_the_child_reaped(NULL, "/missing/program", "/", ENOENT);
	fails_with_the_child_reaped("/missing/tty", self, "/", ENOENT);
	fails_with_the_child_reaped(NULL, self, "/missing", ENOENT);
	/* /dev/null opens, but it can't be a controlling terminal. */
	fails_with_the_child_reaped("/dev/null", self, "/", ENOTTY);
}

static volatile sig_atomic_t timer_ticks;

static void ignore_the_timer(int sig)
{
	(void)sig;
	timer_ticks++;
}

static void goes_on_after_a_signal_interrupts_the_wait_for_the_child(void)
{
	struct sigaction act = { .sa_handler = ignore_the_timer };
	struct itimerval timer = { .it_interval = { .tv_usec = TIMER_US },
				   .it_value = { .tv_usec = TIMER_US } };
	struct itimerval off = { { 0, 0 }, { 0, 0 } };

	sigemptyset(&act.sa_mask);
	CHECK(!sigaction(SIGALRM, &act, NULL));
	CHECK(!setitimer(ITIMER_REAL, &timer, NULL));
	for (int i = 0; i < SPAWNS_UNDER_TIMER; i++)
		fails_with_the_child_reaped(NULL, "/missing/program", "/",
					    ENOENT);
	CHECK(!setitimer(ITIMER_REAL, &off, NULL));
	signal(SIGALRM, SIG_DFL);
	/* A run that was never interrupted proves nothing. */
	CHECK(timer_ticks > 0);
}

static void limits(int resource, rlim_t soft, struct rlimit *saved)
{
	struct rlimit now;

	CHECK(!getrlimit(resource, saved));
	now = *saved;
	now.rlim_cur = soft;
	CHECK(!setrlimit(resource, &now));
}

static int lowest_free_fd(void)
{
	int fd = fcntl(0, F_DUPFD, 0);

	close(fd);
	return fd;
}

static void fails_when_the_pipe_or_its_moved_ends_cannot_be_made(void)
{
	struct pty pty;
	struct report r;
	struct rlimit saved;
	int base;
	int before;

	pty_open(&pty);
	report_on(&r, pty.path);
	base = lowest_free_fd();
	before = count_open_fds();
	/* The pipe needs two fds, and each end is moved to a third and fourth. */
	for (int room = 1; room <= 3; room++) {
		pid_t pid = 0;

		limits(RLIMIT_NOFILE, (rlim_t)(base + room), &saved);
		CHECK(process_spawn(&r.start, &pid) == -EMFILE);
		CHECK(!setrlimit(RLIMIT_NOFILE, &saved));
		CHECK(count_open_fds() == before);
	}
	pty_close(&pty);
}

#define NOBODY 65534

/*
 * The process limit doesn't bind root of the initial user namespace, so the
 * test runs as nobody (the saved id stays root, to come back) with no
 * process allowed.
 */
static void fails_when_the_process_cannot_be_forked(void)
{
	struct pty pty;
	struct report r;
	struct rlimit saved;
	pid_t pid = 0;
	int before;
	int rc;

	pty_open(&pty);
	report_on(&r, pty.path);
	before = count_open_fds();
	limits(RLIMIT_NPROC, 0, &saved);
	CHECK(!setresuid(NOBODY, NOBODY, 0));
	rc = process_spawn(&r.start, &pid);
	CHECK(!setresuid(0, 0, 0));
	CHECK(!setrlimit(RLIMIT_NPROC, &saved));
	CHECK(rc == -EAGAIN);
	CHECK(count_open_fds() == before);
	pty_close(&pty);
}

/* Waits until the child has ended, without reaping it. */
static void wait_until_ended(pid_t pid)
{
	siginfo_t info = { 0 };

	CHECK(waitid(P_PID, (id_t)pid, &info, WEXITED | WNOWAIT) == 0);
	CHECK(info.si_pid == pid);
}

static void reaps_one_ended_child_at_a_time_and_tells_when_none_is_left(void)
{
	pid_t first = fork();
	pid_t second = first > 0 ? fork() : 0;
	pid_t got = 0;

	if (first == 0 || second == 0)
		_exit(0);
	wait_until_ended(first);
	wait_until_ended(second);
	CHECK(process_reap(&got) == 1);
	CHECK(got == first || got == second);
	CHECK(process_reap(&got) == 1);
	CHECK(got == first || got == second);
	CHECK(process_reap(&got) == -ECHILD);
}

static void says_none_ended_while_a_child_still_runs(void)
{
	pid_t child = fork();
	pid_t got = 0;
	int status;

	if (child == 0) {
		pause();
		_exit(0);
	}
	CHECK(process_reap(&got) == 0);
	CHECK(got == 0);
	kill(child, SIGKILL);
	CHECK(waitpid(child, &status, 0) == child);
}

int main(int argc, char **argv)
{
	ssize_t len;

	if (argc > 1 && !strcmp(argv[1], CHILD_FLAG))
		return child_report(argc, argv);
	/* The test's own path, which no one else can change. */
	len = readlink( // Flawfinder: ignore
		"/proc/self/exe", self, sizeof(self) - 1);
	CHECK(len > 0);
	self[len > 0 ? len : 0] = '\0';
	starts_a_clean_session_leader_on_the_terminal();
	starts_a_program_while_the_parents_fds_0_to_2_are_closed();
	keeps_fd_2_when_the_terminal_opens_on_it();
	reports_a_missing_program_a_bad_terminal_and_a_missing_folder();
	goes_on_after_a_signal_interrupts_the_wait_for_the_child();
	fails_when_the_pipe_or_its_moved_ends_cannot_be_made();
	fails_when_the_process_cannot_be_forked();
	reaps_one_ended_child_at_a_time_and_tells_when_none_is_left();
	says_none_ended_while_a_child_still_runs();
	return check_status();
}
