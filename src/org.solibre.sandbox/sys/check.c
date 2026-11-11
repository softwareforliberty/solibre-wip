#include "check.h"

#include <errno.h>
#include <signal.h>
#include <stdbool.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

#define CHILD_FAILED 1 // the status of a child whose case went wrong

/* Runs one case in a child. Return: its wait status, or -errno. */
static int run_in_child(const struct check_case *c)
{
	const struct rlimit no_core = { 0, 0 };
	int status;
	pid_t pid = fork();

	if (pid < 0)
		return -errno;
	if (pid == 0) {
		// A killed child leaves no core file.
		setrlimit(RLIMIT_CORE, &no_core);
		c->run();
		_exit(CHILD_FAILED);
	}
	if (waitpid(pid, &status, 0) < 0)
		return -errno;
	return status;
}

/* Whether a child that ended with @status ended as @c expects. */
static bool ended_as_expected(const struct check_case *c, int status)
{
	if (WIFSIGNALED(status))
		return c->expect == CHECK_EXPECT_KILLED &&
		       WTERMSIG(status) == SIGSYS;
	return c->expect == CHECK_EXPECT_EXIT && WEXITSTATUS(status) == 0;
}

/* Prints the case's line; return: whether it passed. */
static bool report(const struct check_case *c, int status, FILE *out)
{
	if (status < 0) {
		fprintf(out, "sandbox-check: %s: failed (cannot start: %s)\n",
			c->name, strerror(-status));
		return false;
	}
	if (ended_as_expected(c, status)) {
		fprintf(out, "sandbox-check: %s: ok\n", c->name);
		return true;
	}
	if (WIFSIGNALED(status))
		fprintf(out,
			"sandbox-check: %s: failed (killed by signal %d)\n",
			c->name, WTERMSIG(status));
	else
		fprintf(out, "sandbox-check: %s: failed (exited %d)\n", c->name,
			WEXITSTATUS(status));
	return false;
}

int check_run(const struct check_case *cases, size_t count, FILE *out)
{
	bool all_ok = true;

	for (size_t i = 0; i < count; i++) {
		fflush(out);
		all_ok = report(&cases[i], run_in_child(&cases[i]), out) &&
			 all_ok;
	}
	return all_ok ? 0 : 1;
}
