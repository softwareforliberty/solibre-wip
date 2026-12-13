/* Covers: console-shell R28, R29, R32 */
/* Covers: process-identities R4, R5, R6, R7, R25 */
/* Covers: seat-helper-split R22 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

#include <solibre/identities.h>

#include "../../sys/process.h"
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/self.h"
#include "pty.h"
#include "scratch.h"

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
#define DRAIN_POLL_MS 50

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

/* Collects the lines of this process's status that start with a key. */
static void status_lines(const char *const *keys, size_t count, char *out,
			 size_t size)
{
	char line[256];
	FILE *f = fopen("/proc/self/status", "r");

	out[0] = '\0';
	CHECK(f != NULL);
	while (f && fgets(line, sizeof(line), f)) {
		for (size_t i = 0; i < count; i++) {
			if (!strncmp(line, keys[i], strlen(keys[i])))
				snprintf(out + strlen(out), size - strlen(out),
					 "%s", line);
		}
	}
	if (f)
		fclose(f);
}

/* Prints the status lines that show the program's ids and capabilities. */
static void print_identity(void)
{
	static const char *const KEYS[] = { "Uid:",    "Gid:",	  "Groups:",
					    "CapPrm:", "CapEff:", "CapAmb:" };
	char lines[1024];

	status_lines(KEYS, sizeof(KEYS) / sizeof(KEYS[0]), lines,
		     sizeof(lines));
	fputs(lines, stdout);
}

/* Prints field 7 of /proc/self/stat, the controlling terminal's number. */
static void print_tty_nr(void)
{
	char line[512] = "";
	int tty_nr = -1;
	FILE *f = fopen("/proc/self/stat", "r");
	const char *rest;

	if (f && fgets(line, sizeof(line), f)) {
		rest = strrchr(line, ')'); // the name may hold spaces
		if (rest)
			sscanf(rest + 1, " %*c %*d %*d %*d %d", &tty_nr);
	}
	if (f)
		fclose(f);
	printf("tty_nr=%d\n", tty_nr);
}

extern char **environ;

static int child_report(int argc, char **argv)
{
	print_open_fds();
	print_signals();
	print_terminal();
	print_identity();
	print_tty_nr();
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

/*
 * Waits for the child to end while reading what it still writes, so output
 * after its report, such as the coverage library's errors for a file its
 * user can't write, never fills the terminal and blocks its exit.
 */
static void wait_for(const struct pty *pty, pid_t pid)
{
	struct pollfd pfd = { .fd = pty->master, .events = POLLIN };
	char sink[OUT_BYTES];
	int status = 0;
	pid_t got;

	do {
		got = waitpid(pid, &status, WNOHANG);
		if (got == 0 && poll(&pfd, 1, DRAIN_POLL_MS) > 0)
			(void)!read(pty->master, sink, sizeof(sink));
	} while (got == 0);
	CHECK(got == pid);
	if (got == pid)
		CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

/* A start of this program on a terminal, as the caller, to report. */
struct report {
	char *argv[3];
	char *envp[3];
	struct process_start start;
};

static void report_on(struct report *r, const char *device)
{
	r->argv[0] = self;
	r->argv[1] = (char *)CHILD_FLAG;
	r->argv[2] = NULL;
	r->envp[0] = (char *)"GREETING=hello";
	r->envp[1] = (char *)"EMPTY=";
	r->envp[2] = NULL;
	r->start = (struct process_start){ .device = device,
					   .session = PROCESS_ON_TERMINAL,
					   .program = self,
					   .argv = r->argv,
					   .envp = r->envp,
					   .dir = "/",
					   .umask = 022,
					   .uid = getuid(),
					   .gid = getgid() };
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
	wait_for(&pty, pid);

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
	missing.device = other.path;
	missing.program = "/missing/program";

	saves_and_closes_the_standard_fds(saved);
	rc = process_spawn(&r.start, &pid);
	missing_rc = process_spawn(&missing, &(pid_t){ 0 });
	restores_the_standard_fds(saved);

	CHECK(rc == 0);
	/* A failure still reaches the parent: its pipe isn't on fd 0 to 2. */
	CHECK(missing_rc == -ENOENT);
	pty_read_until(&pty, out, sizeof(out), END_MARK);
	wait_for(&pty, pid);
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
	wait_for(&pty, pid);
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

#define DISPLAY_UID SOLIBRE_IDENTITY_DISPLAY_UID
#define DISPLAY_GID SOLIBRE_IDENTITY_DISPLAY_GID
#define NO_CAPS "0000000000000000"
#define STATUS_BYTES 4096

/* Whether the report's Groups line lists no group. */
static bool groups_are_empty(const char *out)
{
	const char *line = strstr(out, "Groups:");

	if (!line)
		return false;
	for (line += strlen("Groups:"); *line && *line != '\n'; line++) {
		if (*line != '\t' && *line != ' ')
			return false;
	}
	return true;
}

/* Reads the id and capability lines of this process into out. */
static void own_identity(char *out, size_t size)
{
	static const char *const KEYS[] = { "Uid:", "Gid:", "Groups:", "Cap" };

	status_lines(KEYS, sizeof(KEYS) / sizeof(KEYS[0]), out, size);
}

/* Starts the report program as the given ids and reads what it printed. */
static void report_as(const struct pty *pty, uid_t uid, gid_t gid, char *out,
		      size_t size)
{
	struct report r;
	pid_t pid = 0;

	report_on(&r, pty->path);
	r.start.uid = uid;
	r.start.gid = gid;
	CHECK(process_spawn(&r.start, &pid) == 0);
	pty_read_until(pty, out, size, END_MARK);
	wait_for(pty, pid);
}

/* Checks the report holds display's four ids each, no group and no cap. */
static void checks_display_ids_without_groups_or_capabilities(const char *out)
{
	char want[128];

	snprintf(want, sizeof(want), "Uid:\t%d\t%d\t%d\t%d\n", DISPLAY_UID,
		 DISPLAY_UID, DISPLAY_UID, DISPLAY_UID);
	CHECK(strstr(out, want) != NULL);
	snprintf(want, sizeof(want), "Gid:\t%d\t%d\t%d\t%d\n", DISPLAY_GID,
		 DISPLAY_GID, DISPLAY_GID, DISPLAY_GID);
	CHECK(strstr(out, want) != NULL);
	CHECK(groups_are_empty(out));
	CHECK(strstr(out, "CapPrm:\t" NO_CAPS "\n") != NULL);
	CHECK(strstr(out, "CapEff:\t" NO_CAPS "\n") != NULL);
	CHECK(strstr(out, "CapAmb:\t" NO_CAPS "\n") != NULL);
}

static void starts_as_an_identity_with_its_ids_and_no_capability(void)
{
	struct pty pty;
	char out[OUT_BYTES];

	pty_open(&pty);
	report_as(&pty, DISPLAY_UID, DISPLAY_GID, out, sizeof(out));
	pty_close(&pty);

	checks_display_ids_without_groups_or_capabilities(out);
}

static void starts_as_root_with_no_groups_even_when_the_parent_has_some(void)
{
	struct pty pty;
	char out[OUT_BYTES];
	gid_t extra[] = { 1, 2 };

	pty_open(&pty);
	CHECK(setgroups(2, extra) == 0);
	report_as(&pty, 0, 0, out, sizeof(out));
	CHECK(setgroups(0, NULL) == 0);
	pty_close(&pty);

	CHECK(strstr(out, "Uid:\t0\t0\t0\t0\n") != NULL);
	CHECK(strstr(out, "Gid:\t0\t0\t0\t0\n") != NULL);
	CHECK(groups_are_empty(out));
}

static void
leaves_the_parents_own_ids_groups_and_capabilities_as_they_were(void)
{
	struct pty pty;
	char out[OUT_BYTES];
	char before[STATUS_BYTES];
	char after[STATUS_BYTES];
	gid_t extra[] = { 1, 2 };

	pty_open(&pty);
	CHECK(setgroups(2, extra) == 0);
	own_identity(before, sizeof(before));
	report_as(&pty, DISPLAY_UID, DISPLAY_GID, out, sizeof(out));
	own_identity(after, sizeof(after));
	CHECK(setgroups(0, NULL) == 0);
	pty_close(&pty);

	CHECK_STR(before, after);
	CHECK(strstr(before, "Groups:\t1 2") != NULL);
}

/* Opens a pty and prepares the start of program in dir as display. */
static void prepare_display(struct pty *pty, struct report *r,
			    const char *program, const char *dir)
{
	pty_open(pty);
	report_on(r, pty->path);
	r->start.program = program;
	r->start.dir = dir;
	r->start.uid = DISPLAY_UID;
	r->start.gid = DISPLAY_GID;
}

/*
 * Starts the report program with one thing changed, as the display
 * identity, and checks that the spawn returns err and the child is reaped.
 */
static void fails_as_display(const char *program, const char *dir, int err)
{
	struct pty pty;
	struct report r;
	pid_t other = 0;
	pid_t pid = 77;

	prepare_display(&pty, &r, program, dir);
	CHECK(process_spawn(&r.start, &pid) == -err);
	CHECK(pid == 77);
	CHECK(process_reap(&other) == -ECHILD);
	pty_close(&pty);
}

/* Starts the program as display and checks that it runs and ends well. */
static void runs_as_display(const char *program, const char *dir)
{
	struct pty pty;
	struct report r;
	pid_t pid = 0;

	prepare_display(&pty, &r, program, dir);
	CHECK(process_spawn(&r.start, &pid) == 0);
	wait_for(&pty, pid);
	pty_close(&pty);
}

/* Lets any user search the folder, so only the item under test blocks. */
static void let_everyone_search(const char *path)
{
	CHECK(chmod(path, 0755) == 0); // Flawfinder: ignore
}

static void fails_with_eacces_for_what_the_identity_cannot_reach(int argc,
								 char **argv)
{
	char root[SCRATCH_PATH_BYTES];
	char open_dir[SCRATCH_PATH_BYTES];
	char locked[SCRATCH_PATH_BYTES];
	char open_program[SCRATCH_PATH_BYTES];
	char locked_program[SCRATCH_PATH_BYTES];

	scratch_enter(root, sizeof(root), "identity", argc, argv);
	if (argc > 1)
		let_everyone_search(argv[1]);
	let_everyone_search(root);
	scratch_path_under(root, open_dir, sizeof(open_dir), "open");
	scratch_path_under(root, locked, sizeof(locked), "locked");
	scratch_path_under(root, open_program, sizeof(open_program), "open.sh");
	scratch_path_under(root, locked_program, sizeof(locked_program),
			   "locked.sh");
	CHECK(mkdir(open_dir, 0755) == 0);
	CHECK(mkdir(locked, 0700) == 0);
	scratch_write_file(open_program, "#!/bin/sh\n");
	scratch_write_file(locked_program, "#!/bin/sh\n");
	CHECK(chmod(open_program, 0755) == 0);	 // Flawfinder: ignore
	CHECK(chmod(locked_program, 0700) == 0); // Flawfinder: ignore

	/* What display can reach works, so only the 0700 items below block. */
	runs_as_display(open_program, open_dir);
	fails_as_display(self, locked, EACCES);
	fails_as_display(locked_program, "/", EACCES);
}

static void starts_a_service_with_no_controlling_terminal(void)
{
	struct pty pty;
	struct report r;
	char out[OUT_BYTES];
	char before[STATUS_BYTES];
	char after[STATUS_BYTES];
	char want[128];
	gid_t extra[] = { 1, 2 };
	pid_t pid = 0;

	pty_open(&pty);
	report_on(&r, pty.path);
	r.start.session = PROCESS_AS_SERVICE;
	r.start.uid = DISPLAY_UID;
	r.start.gid = DISPLAY_GID;
	CHECK(setgroups(2, extra) == 0);
	own_identity(before, sizeof(before));
	CHECK(process_spawn(&r.start, &pid) == 0);
	pty_read_until(&pty, out, sizeof(out), END_MARK);
	wait_for(&pty, pid);
	own_identity(after, sizeof(after));
	CHECK(setgroups(0, NULL) == 0);
	pty_close(&pty);

	CHECK(has_line(out, "leader=1"));
	CHECK(has_line(out, "ctty=0"));
	CHECK(has_line(out, "tty_nr=0"));
	CHECK(has_line(out, "fds=0 1 2 "));
	for (int fd = 0; fd < 3; fd++) {
		snprintf(want, sizeof(want), "rw%d=1", fd);
		CHECK(has_line(out, want));
	}
	checks_display_ids_without_groups_or_capabilities(out);
	CHECK_STR(before, after);
}

static void fails_for_a_service_whose_device_is_missing(void)
{
	struct report r;
	pid_t pid = 0;
	pid_t other = 0;

	report_on(&r, "/missing/tty");
	r.start.session = PROCESS_AS_SERVICE;
	CHECK(process_spawn(&r.start, &pid) == -ENOENT);
	CHECK(process_reap(&other) == -ECHILD);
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

static void reaps_a_child_killed_by_a_signal_with_that_signal(void)
{
	pid_t child = fork();
	pid_t got = 0;
	int signal = -1;

	if (child == 0) {
		pause();
		_exit(0);
	}
	CHECK(kill(child, SIGKILL) == 0);
	wait_until_ended(child);
	CHECK(process_reap_signal(&got, &signal) == 1);
	CHECK(got == child);
	CHECK(signal == SIGKILL);
	CHECK(process_reap_signal(&got, &signal) == -ECHILD);
}

static void reaps_a_child_that_exited_with_signal_0_whatever_its_status(void)
{
	pid_t child = fork();
	pid_t got = 0;
	int signal = -1;

	if (child == 0)
		_exit(SIGKILL);
	wait_until_ended(child);
	CHECK(process_reap_signal(&got, &signal) == 1);
	CHECK(got == child);
	CHECK(signal == 0);
}

static void
signal_reap_says_none_ended_while_a_child_runs_and_leaves_signal(void)
{
	pid_t child = fork();
	pid_t got = 0;
	int signal = -1;
	int status;

	if (child == 0) {
		pause();
		_exit(0);
	}
	CHECK(process_reap_signal(&got, &signal) == 0);
	CHECK(got == 0);
	CHECK(signal == -1);
	kill(child, SIGKILL);
	CHECK(waitpid(child, &status, 0) == child);
}

int main(int argc, char **argv)
{
	if (argc > 1 && !strcmp(argv[1], CHILD_FLAG))
		return child_report(argc, argv);
	self_path(self, sizeof(self));
	starts_a_clean_session_leader_on_the_terminal();
	starts_a_program_while_the_parents_fds_0_to_2_are_closed();
	keeps_fd_2_when_the_terminal_opens_on_it();
	reports_a_missing_program_a_bad_terminal_and_a_missing_folder();
	starts_as_an_identity_with_its_ids_and_no_capability();
	starts_as_root_with_no_groups_even_when_the_parent_has_some();
	leaves_the_parents_own_ids_groups_and_capabilities_as_they_were();
	fails_with_eacces_for_what_the_identity_cannot_reach(argc, argv);
	starts_a_service_with_no_controlling_terminal();
	fails_for_a_service_whose_device_is_missing();
	goes_on_after_a_signal_interrupts_the_wait_for_the_child();
	fails_when_the_pipe_or_its_moved_ends_cannot_be_made();
	fails_when_the_process_cannot_be_forked();
	reaps_one_ended_child_at_a_time_and_tells_when_none_is_left();
	says_none_ended_while_a_child_still_runs();
	reaps_a_child_killed_by_a_signal_with_that_signal();
	reaps_a_child_that_exited_with_signal_0_whatever_its_status();
	signal_reap_says_none_ended_while_a_child_runs_and_leaves_signal();
	return check_status();
}
