#include "paths.h"

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include "../core/paths.h"
#include "../sandbox.h"

/*
 * Landlock's calls, structs and constants are defined here by their ABI
 * values and layouts, and not read from <linux/landlock.h>: the glibc build's
 * copy lacks the device ioctl right. The numbers are the same on x86-64 and
 * aarch64.
 */
#ifndef SYS_landlock_create_ruleset
#define SYS_landlock_create_ruleset 444
#define SYS_landlock_add_rule 445
#define SYS_landlock_restrict_self 446
#endif
#define CREATE_RULESET_VERSION (1U << 0)
#define RULE_PATH_BENEATH 1
#define STATX_TYPE_BIT 0x1U
#define AT_EMPTY_PATH_FLAG 0x1000
#define MODE_TYPE 0170000
#define MODE_DIR 0040000

struct ruleset_attr {
	uint64_t handled_access_fs;
};

struct path_beneath_attr {
	uint64_t allowed_access;
	int32_t parent_fd;
} __attribute__((packed));

/* The front of the kernel's struct statx, which is 256 bytes in all. */
struct statx_buf {
	uint32_t mask;
	uint32_t blksize;
	uint64_t attributes;
	uint32_t nlink;
	uint32_t uid;
	uint32_t gid;
	uint16_t mode;
	uint16_t spare;
	unsigned char rest[224];
};

/* The ABI of the running kernel's Landlock, or a negative errno. */
static int landlock_abi(void)
{
	long abi = syscall(SYS_landlock_create_ruleset, NULL, 0,
			   CREATE_RULESET_VERSION);

	if (abi < 0)
		return (errno == ENOSYS || errno == EOPNOTSUPP) ? -EOPNOTSUPP :
								  -errno;
	return abi < SANDBOX_LANDLOCK_MIN_ABI ? -EOPNOTSUPP : (int)abi;
}

/* Whether the kernel takes a ruleset that handles exactly @mask. */
static bool kernel_takes(uint64_t mask)
{
	struct ruleset_attr attr = { .handled_access_fs = mask };
	long fd = syscall(SYS_landlock_create_ruleset, &attr, sizeof(attr), 0);

	if (fd < 0)
		return false;
	syscall(SYS_close, (int)fd);
	return true;
}

int sandbox_paths_kernel_handled(uint64_t *handled)
{
	uint64_t mask, wider;
	int abi = landlock_abi();
	int err;

	if (abi < 0)
		return abi;
	err = sandbox_paths_handled(abi, &mask);
	if (err)
		return err;
	/* The table's set has no gaps, so the next right is the next bit. */
	wider = mask | (mask + 1);
	while (wider != mask && kernel_takes(wider)) {
		mask = wider;
		wider = mask | (mask + 1);
	}
	*handled = mask;
	return 0;
}

/* Whether @fd is a folder, in @is_dir: 0, or a negative errno. */
static int is_folder(int fd, bool *is_dir)
{
	struct statx_buf info;

	if (syscall(SYS_statx, fd, "", AT_EMPTY_PATH_FLAG, STATX_TYPE_BIT,
		    &info) < 0)
		return -errno;
	*is_dir = (info.mode & MODE_TYPE) == MODE_DIR;
	return 0;
}

static int add_rules(int ruleset, uint64_t handled,
		     const struct sandbox_path_rule *rules, size_t count,
		     const bool *is_dir)
{
	for (size_t i = 0; i < count; i++) {
		struct path_beneath_attr rule = {
			.allowed_access = sandbox_paths_grant(
				rules[i].rights, is_dir[i], handled),
			.parent_fd = rules[i].fd,
		};

		if (syscall(SYS_landlock_add_rule, ruleset, RULE_PATH_BENEATH,
			    &rule, 0) < 0)
			return -errno;
	}
	return 0;
}

/* Makes the ruleset of @attr from the checked rules, and enters it. */
static int enter_ruleset(const struct ruleset_attr *attr,
			 const struct sandbox_path_rule *rules, size_t count,
			 const bool *is_dir)
{
	long ruleset;
	int err;

	if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) < 0)
		return -errno;
	ruleset = syscall(SYS_landlock_create_ruleset, attr, sizeof(*attr), 0);
	if (ruleset < 0)
		return -errno;
	err = add_rules((int)ruleset, attr->handled_access_fs, rules, count,
			is_dir);
	if (!err && syscall(SYS_landlock_restrict_self, (int)ruleset, 0) < 0)
		err = -errno;
	syscall(SYS_close, (int)ruleset);
	return err;
}

int sandbox_restrict_paths(const struct sandbox_path_rule *rules, size_t count)
{
	bool is_dir[SANDBOX_MAX_PATH_RULES];
	struct ruleset_attr attr;
	int err;

	if (!sandbox_paths_args_ok(rules, count))
		return -EINVAL;
	err = sandbox_paths_kernel_handled(&attr.handled_access_fs);
	if (err)
		return err;
	for (size_t i = 0; i < count; i++) {
		err = is_folder(rules[i].fd, &is_dir[i]);
		if (err)
			return err;
	}
	err = sandbox_paths_check(rules, count, is_dir);
	if (err)
		return err;
	return enter_ruleset(&attr, rules, count, is_dir);
}
