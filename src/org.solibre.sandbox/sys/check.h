/*
 * The case runner of sandbox-check: runs each case in a child of its own and
 * reports how the child ended.
 */
#ifndef SANDBOX_CHECK_H
#define SANDBOX_CHECK_H

#include <stddef.h>
#include <stdio.h>

#define CHECK_EXPECT_EXIT 0   // the child exits with status 0
#define CHECK_EXPECT_KILLED 1 // the child is killed by SIGSYS

/**
 * struct check_case - One case of sandbox-check.
 * @name: What the case proves, as its line prints it.
 * @run: The case, run in a child; it ends the child itself.
 * @expect: CHECK_EXPECT_EXIT or CHECK_EXPECT_KILLED.
 */
struct check_case {
	const char *name;
	void (*run)(void);
	int expect;
};

/**
 * check_run() - Run the cases in order, each in a forked child.
 * @cases: The cases.
 * @count: How many.
 * @out: Where the lines go; flushed before each fork.
 *
 * The child sets RLIMIT_CORE to 0, so a killed child leaves no file, then
 * runs the case, and fails if the case returns. One line per case:
 * "sandbox-check: <name>: ok" or "...: failed (<reason>)".
 *
 * Return: 0 when every case passed, 1 otherwise.
 */
int check_run(const struct check_case *cases, size_t count, FILE *out);

#endif /* SANDBOX_CHECK_H */
