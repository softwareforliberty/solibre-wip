/*
 * sandbox-check: proves the sandbox helper in the booted system (R17, R18).
 * Each case runs in a child of its own, under a list that allows what the
 * child needs to finish, and the parent checks how the child ended.
 */
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <sys/syscall.h>
#include <unistd.h>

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
