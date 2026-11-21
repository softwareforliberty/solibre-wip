/* Covers: seat-helper-split R36, Q1 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../../../src/org.solibre.sandbox/sandbox.h"
#include "../../../src/org.solibre.sandbox/sys/paths.h"
#include "../../support/check.h"

/* What the test says the child saw, from 0 (all as expected) up. */
#define SEEN_UNSUPPORTED 100

#define CREATE_RULESET 444

static char dir[64];
static char file[96];

/* Runs @fn in a child, which exits with its return value, and returns it; -1
 * when the child did not exit. */
static int in_child(int (*fn)(void))
{
	int status = 0;
	pid_t pid;

	fflush(stdout);
	pid = fork();
	if (pid == 0)
		_exit(fn());
	CHECK(pid > 0);
	CHECK(waitpid(pid, &status, 0) == pid);
	return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static int open_dir(void)
{
	return open(dir, O_RDONLY | O_DIRECTORY);
}

/* Whether @path opens with @flags. */
static int can_open(const char *path, int flags)
{
	int fd = open(path, flags);

	if (fd < 0)
		return 0;
	close(fd);
	return 1;
}

/* Whether @path fails to open with @flags, with EACCES. */
static int refused(const char *path, int flags)
{
	return !can_open(path, flags) && errno == EACCES;
}

/* Whether the child can still read what no rule names and has not set
 * no_new_privs, which was @privs when it started (a container that forbids new
 * privileges starts with it set): what a refused call must leave. */
static int nothing_changed(int privs)
{
	return can_open("/proc/self/maps", O_RDONLY) &&
	       prctl(PR_GET_NO_NEW_PRIVS, 0, 0, 0, 0) == privs;
}

static int rules_allow_and_refuse(void)
{
	struct sandbox_path_rule rule = {
		open_dir(), SANDBOX_PATH_READ | SANDBOX_PATH_WRITE
	};
	int err = sandbox_restrict_paths(&rule, 1);

	close(rule.fd);
	if (err == -EOPNOTSUPP)
		return SEEN_UNSUPPORTED;
	if (err != 0)
		return 1;
	if (!can_open(file, O_RDWR))
		return 2;
	if (!refused("/proc/self/maps", O_RDONLY))
		return 3;
	if (unlink(file) == 0 || errno != EACCES)
		return 4;
	if (!refused("/dev/null", O_RDWR))
		return 5;
	if (prctl(PR_GET_NO_NEW_PRIVS, 0, 0, 0, 0) != 1)
		return 6;
	return 0;
}

static int a_file_rule_covers_that_file_alone(void)
{
	struct sandbox_path_rule rule = { open(file, O_PATH),
					  SANDBOX_PATH_READ };
	int err = sandbox_restrict_paths(&rule, 1);

	close(rule.fd);
	if (err != 0)
		return 1;
	if (!can_open(file, O_RDONLY))
		return 2;
	if (!refused(file, O_WRONLY))
		return 3;
	if (!refused("/proc/self/maps", O_RDONLY))
		return 4;
	return 0;
}

static int removal_only_in_a_folder_with_the_right(void)
{
	char other[96];
	struct sandbox_path_rule rule = { open_dir(), SANDBOX_PATH_READ };
	struct sandbox_path_rule remove = { -1, SANDBOX_PATH_REMOVE };
	int err;

	snprintf(other, sizeof(other), "%s/b", dir);
	close(open(other, O_CREAT | O_WRONLY, 0600));
	err = sandbox_restrict_paths(&rule, 1);
	close(rule.fd);
	if (err != 0)
		return 1;
	if (unlink(other) == 0 || errno != EACCES)
		return 2;
	remove.fd = open_dir();
	err = sandbox_restrict_paths(&remove, 1);
	close(remove.fd);
	if (err != 0)
		return 3;
	if (unlink(other) == 0 || errno != EACCES)
		return 4; /* the second call only narrows the first */
	return 0;
}

static int the_remove_right_removes(void)
{
	char other[96];
	struct sandbox_path_rule remove = { open_dir(), SANDBOX_PATH_REMOVE };
	int err;

	snprintf(other, sizeof(other), "%s/c", dir);
	close(open(other, O_CREAT | O_WRONLY, 0600));
	err = sandbox_restrict_paths(&remove, 1);
	close(remove.fd);
	if (err != 0)
		return 1;
	if (unlink(other) != 0)
		return 2;
	if (can_open("/proc/self/maps", O_RDONLY))
		return 3;
	return 0;
}

/* TCGETS on /dev/null: the kernel answers ENOTTY, unless Landlock refuses the
 * ioctl first with EACCES. */
static int tcgets_on_dev_null(unsigned int rights)
{
	struct sandbox_path_rule rule = { open("/dev", O_RDONLY | O_DIRECTORY),
					  rights };
	int fd, err = sandbox_restrict_paths(&rule, 1);

	close(rule.fd);
	if (err != 0)
		return -1;
	/* Landlock takes a file's ioctl rights from the rules at its open. */
	fd = open("/dev/null", O_RDWR);
	if (fd < 0)
		return -1;
	err = ioctl(fd, TCGETS) < 0 ? errno : 0;
	close(fd);
	return err;
}

static int a_device_ioctl_is_allowed_with_the_device_right(void)
{
	return tcgets_on_dev_null(SANDBOX_PATH_READ | SANDBOX_PATH_WRITE |
				  SANDBOX_PATH_DEVICE) == ENOTTY ?
		       0 :
		       1;
}

static int a_device_ioctl_is_refused_without_it(void)
{
	return tcgets_on_dev_null(SANDBOX_PATH_READ | SANDBOX_PATH_WRITE) ==
			       EACCES ?
		       0 :
		       1;
}

/* The result of each list a call must refuse, each with nothing changed:
 * 0 when all are, else the number of the first that was not. */
static int each_bad_list_changes_nothing(void)
{
	struct sandbox_path_rule none = { open_dir(), 0 };
	struct sandbox_path_rule unknown = { open_dir(), 0x10u };
	struct sandbox_path_rule on_file = { open(file, O_PATH),
					     SANDBOX_PATH_REMOVE };
	struct sandbox_path_rule many[SANDBOX_MAX_PATH_RULES + 1];
	struct sandbox_path_rule closed = { 999, SANDBOX_PATH_READ };
	int privs = prctl(PR_GET_NO_NEW_PRIVS, 0, 0, 0, 0);
	int failed = 0;

	for (size_t i = 0; i <= SANDBOX_MAX_PATH_RULES; i++) {
		many[i].fd = open_dir();
		many[i].rights = SANDBOX_PATH_READ;
	}
	if (sandbox_restrict_paths(NULL, 1) != -EINVAL ||
	    !nothing_changed(privs))
		failed = 1;
	else if (sandbox_restrict_paths(many, SANDBOX_MAX_PATH_RULES + 1) !=
			 -EINVAL ||
		 !nothing_changed(privs))
		failed = 2;
	else if (sandbox_restrict_paths(&none, 1) != -EINVAL ||
		 !nothing_changed(privs))
		failed = 3;
	else if (sandbox_restrict_paths(&unknown, 1) != -EINVAL ||
		 !nothing_changed(privs))
		failed = 4;
	else if (sandbox_restrict_paths(&on_file, 1) != -EINVAL ||
		 !nothing_changed(privs))
		failed = 5;
	else if (sandbox_restrict_paths(&closed, 1) != -EBADF ||
		 !nothing_changed(privs))
		failed = 6;
	for (size_t i = 0; i <= SANDBOX_MAX_PATH_RULES; i++)
		close(many[i].fd);
	close(none.fd);
	close(unknown.fd);
	close(on_file.fd);
	return failed;
}

static int no_rules_refuses_every_open(void)
{
	if (sandbox_restrict_paths(NULL, 0) != 0)
		return 1;
	if (!refused("/proc/self/maps", O_RDONLY))
		return 2;
	return 0;
}

/* Whether the kernel accepts a ruleset handling exactly @mask. */
static int kernel_accepts(uint64_t mask)
{
	long fd = syscall(CREATE_RULESET, &mask, sizeof(mask), 0);

	if (fd >= 0)
		close((int)fd);
	return fd >= 0;
}

static void the_handled_set_holds_every_bit_the_kernel_accepts(void)
{
	uint64_t handled = 0;

	CHECK(sandbox_paths_kernel_handled(&handled) == 0);
	CHECK(handled != 0);
	for (int bit = 0; bit < 64; bit++) {
		uint64_t one = 1ULL << bit;

		CHECK(kernel_accepts(one) == ((handled & one) != 0));
	}
	CHECK(kernel_accepts(handled));
}

/* The result of restricting to the first two of @rules, whose descriptors it
 * closes. */
static int restrict_two_and_close(struct sandbox_path_rule *rules)
{
	int err = sandbox_restrict_paths(rules, 2);

	close(rules[0].fd);
	close(rules[1].fd);
	return err;
}

/* Two rules in a list that holds a third entry past its count: both rules
 * apply, and the entry past the count is never read. */
static int every_rule_of_the_list_applies_and_no_more(void)
{
	struct sandbox_path_rule rules[3] = {
		{ open_dir(), SANDBOX_PATH_READ | SANDBOX_PATH_WRITE },
		{ open("/dev", O_RDONLY | O_DIRECTORY), SANDBOX_PATH_READ },
		{ 999, SANDBOX_PATH_READ },
	};
	if (restrict_two_and_close(rules) != 0)
		return 1;
	if (!can_open(file, O_RDWR))
		return 2;
	if (!can_open("/dev/null", O_RDONLY))
		return 3;
	if (!can_open("/dev", O_RDONLY | O_DIRECTORY))
		return 5; /* the second rule is a folder's: it lists too */
	if (!refused("/proc/self/maps", O_RDONLY))
		return 4;
	return 0;
}

/* A file as the second of two rules gets the rights of a file. */
static int a_file_after_a_folder_gets_the_rights_of_a_file(void)
{
	struct sandbox_path_rule rules[2] = {
		{ open_dir(), SANDBOX_PATH_READ },
		{ open(file, O_PATH), SANDBOX_PATH_READ },
	};
	if (restrict_two_and_close(rules) != 0)
		return 1;
	if (!can_open(file, O_RDONLY))
		return 2;
	if (!refused(file, O_WRONLY))
		return 3;
	return 0;
}

/* The ruleset's descriptor may be 0: descriptor 0 is not a failure. The
 * rule's own descriptor is moved above 0 first, as 0 may be what open_dir
 * returned when the test runs with standard input closed (closing 0 is then
 * a no-op). */
static int a_ruleset_that_is_descriptor_zero_is_entered(void)
{
	int opened = open_dir();
	struct sandbox_path_rule rule = { fcntl(opened, F_DUPFD, 10),
					  SANDBOX_PATH_READ };
	int err;

	close(opened);
	if (rule.fd < 0)
		return 3;
	close(0);
	err = sandbox_restrict_paths(&rule, 1);
	close(rule.fd);
	if (err != 0)
		return 1;
	return refused("/proc/self/maps", O_RDONLY) ? 0 : 2;
}

/* The result of a call whose Landlock ruleset call fails with @errnum, which
 * a filter makes of it: 0 when it is @want, else 1 (2 when no filter). */
static int restrict_when_landlock_fails_with(int errnum, int want)
{
	struct sock_filter filter[] = {
		BPF_STMT(BPF_LD | BPF_W | BPF_ABS,
			 offsetof(struct seccomp_data, nr)),
		BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, CREATE_RULESET, 0, 1),
		BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | (unsigned)errnum),
		BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
	};
	struct sock_fprog program = { sizeof(filter) / sizeof(filter[0]),
				      filter };
	struct sandbox_path_rule rule;
	int err;

	if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) < 0 ||
	    prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &program) < 0)
		return 2;
	rule.fd = open_dir();
	rule.rights = SANDBOX_PATH_READ;
	err = sandbox_restrict_paths(&rule, 1);
	close(rule.fd);
	return err == want ? 0 : 1;
}

/* A kernel without Landlock is -EOPNOTSUPP... */
static int a_kernel_without_the_call_is_unsupported(void)
{
	return restrict_when_landlock_fails_with(ENOSYS, -EOPNOTSUPP);
}

/* ...and any other failure of the call is its own errno. */
static int another_failure_of_the_call_is_its_errno(void)
{
	return restrict_when_landlock_fails_with(EPERM, -EPERM);
}

int main(void)
{
	int result;

	snprintf(dir, sizeof(dir), "/tmp/sandbox-paths-XXXXXX");
	CHECK(mkdtemp(dir) != NULL);
	snprintf(file, sizeof(file), "%s/a", dir);
	close(open(file, O_CREAT | O_WRONLY, 0600));

	result = in_child(rules_allow_and_refuse);
	if (result == SEEN_UNSUPPORTED) {
		printf("Landlock is not available here\n");
		CHECK(0);
	} else {
		CHECK(result == 0);
	}
	CHECK(in_child(a_file_rule_covers_that_file_alone) == 0);
	CHECK(in_child(removal_only_in_a_folder_with_the_right) == 0);
	CHECK(in_child(the_remove_right_removes) == 0);
	CHECK(in_child(a_device_ioctl_is_allowed_with_the_device_right) == 0);
	CHECK(in_child(a_device_ioctl_is_refused_without_it) == 0);
	CHECK(in_child(each_bad_list_changes_nothing) == 0);
	CHECK(in_child(no_rules_refuses_every_open) == 0);
	CHECK(in_child(every_rule_of_the_list_applies_and_no_more) == 0);
	CHECK(in_child(a_file_after_a_folder_gets_the_rights_of_a_file) == 0);
	CHECK(in_child(a_ruleset_that_is_descriptor_zero_is_entered) == 0);
	CHECK(in_child(a_kernel_without_the_call_is_unsupported) == 0);
	CHECK(in_child(another_failure_of_the_call_is_its_errno) == 0);
	the_handled_set_holds_every_bit_the_kernel_accepts();
	unlink(file);
	rmdir(dir);
	return check_status();
}
