/*
 * sandbox-check: proves the sandbox helper in the booted system (R17, R18).
 * Each case runs in a child of its own, under a list that allows what the
 * child needs to finish, and the parent checks how the child ended.
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <solibre/paths.h>

#include "sandbox.h"
#include "sys/check.h"

#define X32_BIT 0x40000000L
#define EXIT_USAGE 2
#define COUNT(list) (sizeof(list) / sizeof((list)[0]))

/* The call any case needs to end its child. */
#define ENDING_CALL                                 \
	{                                           \
		.syscall = SYS_exit_group, .err = 0 \
	}

/* Enters the sandbox with the rules; a refusal ends the child as failed. */
static void enter(const struct sandbox_rule *rules, size_t count)
{
	if (sandbox_enter(rules, count) != 0)
		_exit(CHILD_FAILED);
}

static void case_allowed(void)
{
	const struct sandbox_rule rules[] = {
		{ .syscall = SYS_getpid, .err = 0 }, ENDING_CALL
	};

	enter(rules, COUNT(rules));
	_exit(syscall(SYS_getpid) > 0 ? 0 : CHILD_FAILED);
}

static void case_listed_errno(void)
{
	const struct sandbox_rule rules[] = {
		{ .syscall = SYS_getppid, .err = ENOSYS }, ENDING_CALL
	};
	long got;

	enter(rules, COUNT(rules));
	got = syscall(SYS_getppid);
	_exit(got == -1 && errno == ENOSYS ? 0 : CHILD_FAILED);
}

static void case_unlisted(void)
{
	const struct sandbox_rule rules[] = { ENDING_CALL };

	enter(rules, COUNT(rules));
	syscall(SYS_getuid);
	_exit(0); // reached only when the call was not killed
}

/* The thread waits for the drop, then calls what the list leaves out. */
static void *thread_main(void *arg)
{
	const int *fds = arg;
	char byte;

	if (read(fds[0], &byte, 1) == 1)
		syscall(SYS_getuid);
	_exit(0); // reached only when the call was not killed
}

static void case_other_thread(void)
{
	const struct sandbox_rule rules[] = { { .syscall = SYS_read, .err = 0 },
					      { .syscall = SYS_write,
						.err = 0 },
					      ENDING_CALL };
	int wake[2];
	int never[2];
	pthread_t thread;
	char byte = 'x';

	if (pipe(wake) < 0 || pipe(never) < 0 ||
	    pthread_create(&thread, NULL, thread_main, wake) != 0)
		_exit(CHILD_FAILED);
	enter(rules, COUNT(rules));
	if (write(wake[1], &byte, 1) != 1)
		_exit(CHILD_FAILED);
	// Waits on a pipe nobody writes; the thread ends the process.
	if (read(never[0], &byte, 1) < 0)
		_exit(CHILD_FAILED);
	_exit(CHILD_FAILED);
}

static void case_ia32(void)
{
	const struct sandbox_rule rules[] = {
		{ .syscall = SYS_getpid, .err = 0 }, ENDING_CALL
	};
	long number = SYS_getpid;

	enter(rules, COUNT(rules));
	// The 32-bit entry reads ebx, ecx and edx as arguments and zeroes r8
	// to r11.
	__asm__ volatile("int $0x80"
			 : "+a"(number)
			 : "b"(0L), "c"(0L), "d"(0L)
			 : "r8", "r9", "r10", "r11", "cc", "memory");
	_exit(0); // reached only when the call was not killed
}

static void case_x32(void)
{
	const struct sandbox_rule rules[] = {
		{ .syscall = SYS_getpid, .err = 0 }, ENDING_CALL
	};

	enter(rules, COUNT(rules));
	syscall(SYS_getpid | X32_BIT);
	_exit(0); // reached only when the call was not killed
}

/*
 * One path of the case: a folder from <solibre/paths.h> and the names beneath
 * it, which the kernel defines.
 */
struct place {
	const char *folder;
	const char *name;
};

static const struct place REFUSED_READ_WRITE[] = {
	{ SOLIBRE_PATH_VIRTUAL_PROCESSES, "sys/kernel/core_pattern" },
	{ SOLIBRE_PATH_VIRTUAL_PROCESSES, "sysrq-trigger" },
	{ SOLIBRE_PATH_VIRTUAL_DEVICES, "vda" },
};
static const struct place REFUSED_READ = { SOLIBRE_PATH_VIRTUAL_KERNEL,
					   "kernel/uevent_seqnum" };
static const struct place INPUT = { SOLIBRE_PATH_VIRTUAL_DEVICES, "input" };
static const struct place DRI = { SOLIBRE_PATH_VIRTUAL_DEVICES, "dri" };

/* Writes the place's path to @out, which holds PATH_MAX bytes. */
static const char *path_of(const struct place *place, char *out)
{
	int n = snprintf(out, PATH_MAX, "%s/%s", place->folder, place->name);

	return n < 0 || (size_t)n >= PATH_MAX ? "" : out;
}

/* Whether the place opens with @flags, closing it again. */
static bool opens(const struct place *place, int flags)
{
	char path[PATH_MAX];
	int fd = open(path_of(place, path), flags);

	if (fd < 0)
		return false;
	close(fd);
	return true;
}

/* Whether opening the place with @flags fails with EACCES. */
static bool refused(const struct place *place, int flags)
{
	return !opens(place, flags) && errno == EACCES;
}

/*
 * Whether every path the case tests opens as it should, before the rules
 * (@want true) or is refused after them (@want false).
 */
static bool tested_paths_are(bool want)
{
	bool ok = true;

	for (size_t i = 0; i < COUNT(REFUSED_READ_WRITE); i++)
		ok &= want ? opens(&REFUSED_READ_WRITE[i], O_RDWR) :
			     refused(&REFUSED_READ_WRITE[i], O_RDWR);
	ok &= want ? opens(&REFUSED_READ, O_RDONLY) :
		     refused(&REFUSED_READ, O_RDONLY);
	return ok;
}

/* Whether an event node of the input folder opens read-write. */
static bool opens_an_event_node(void)
{
	char path[PATH_MAX];
	DIR *dir = opendir(path_of(&INPUT, path));
	struct dirent *entry;
	bool ok = false;

	if (!dir)
		return false;
	for (entry = readdir(dir); entry && !ok; entry = readdir(dir)) {
		int fd;

		if (strncmp(entry->d_name, "event", 5))
			continue;
		fd = openat(dirfd(dir), entry->d_name, O_RDWR | O_NONBLOCK);
		ok = fd >= 0;
		if (ok)
			close(fd);
	}
	closedir(dir);
	return ok;
}

/*
 * The device helper's rules (seat-helper-split R35) on the booted system's
 * paths (R37): what they leave out fails with EACCES, though the process is
 * root and could open it a moment before; a node beneath what they allow
 * opens. The case makes, removes and writes no file.
 */
static void case_paths(void)
{
	const unsigned int rights =
		SANDBOX_PATH_READ | SANDBOX_PATH_WRITE | SANDBOX_PATH_DEVICE;
	char dri_path[PATH_MAX], input_path[PATH_MAX];
	struct sandbox_path_rule rules[] = {
		{ open(path_of(&DRI, dri_path), O_RDONLY | O_DIRECTORY),
		  rights },
		{ open(path_of(&INPUT, input_path), O_RDONLY | O_DIRECTORY),
		  rights },
	};
	bool ready = rules[0].fd >= 0 && rules[1].fd >= 0;

	/* Root opens all four now, so the refusals after mean something. */
	if (!ready || !tested_paths_are(true))
		_exit(CHILD_FAILED);
	if (sandbox_restrict_paths(rules, COUNT(rules)))
		_exit(CHILD_FAILED);
	_exit(tested_paths_are(false) && opens_an_event_node() ? 0 :
								 CHILD_FAILED);
}

static const struct check_case CASES[] = {
	{ .name = "allowed call runs",
	  .run = case_allowed,
	  .expect = CHECK_EXPECT_EXIT },
	{ .name = "listed call fails with its errno",
	  .run = case_listed_errno,
	  .expect = CHECK_EXPECT_EXIT },
	{ .name = "unlisted call kills the process",
	  .run = case_unlisted,
	  .expect = CHECK_EXPECT_KILLED },
	{ .name = "other thread is filtered",
	  .run = case_other_thread,
	  .expect = CHECK_EXPECT_KILLED },
	{ .name = "32-bit call kills the process",
	  .run = case_ia32,
	  .expect = CHECK_EXPECT_KILLED },
	{ .name = "x32 call kills the process",
	  .run = case_x32,
	  .expect = CHECK_EXPECT_KILLED },
	{ .name = "path rules refuse what they leave out",
	  .run = case_paths,
	  .expect = CHECK_EXPECT_EXIT },
};

int main(int argc, char **argv)
{
	(void)argv;
	if (argc > 1) {
		fputs("usage: sandbox-check\n", stderr);
		return EXIT_USAGE;
	}
	return check_run(CASES, COUNT(CASES), stdout);
}
