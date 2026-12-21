#include "paths.h"

#include <errno.h>
#include <stdbool.h>

/*
 * Landlock's filesystem rights by value, so that an older header need not
 * name them, and the ABI that added each.
 */
#define FS_EXECUTE (1ULL << 0)
#define FS_WRITE_FILE (1ULL << 1)
#define FS_READ_FILE (1ULL << 2)
#define FS_READ_DIR (1ULL << 3)
#define FS_REMOVE_DIR (1ULL << 4)
#define FS_REMOVE_FILE (1ULL << 5)
#define FS_MAKE_ALL (0x7fULL << 6)   // char, dir, reg, sock, fifo, block, sym
#define FS_REFER (1ULL << 13)	     // ABI 2
#define FS_TRUNCATE (1ULL << 14)     // ABI 3
#define FS_IOCTL_DEV (1ULL << 15)    // ABI 5
#define FS_RESOLVE_UNIX (1ULL << 16) // ABI 9
#define FS_RESOLVE_UNIX_ABI 9
#define ALL_RIGHTS                                                      \
	(SANDBOX_PATH_READ | SANDBOX_PATH_WRITE | SANDBOX_PATH_DEVICE | \
	 SANDBOX_PATH_REMOVE | SANDBOX_PATH_CONNECT)

int sandbox_paths_handled(int abi, uint64_t *handled)
{
	uint64_t mask = FS_EXECUTE | FS_WRITE_FILE | FS_READ_FILE |
			FS_READ_DIR | FS_REMOVE_DIR | FS_REMOVE_FILE |
			FS_MAKE_ALL | FS_REFER | FS_TRUNCATE | FS_IOCTL_DEV;

	if (abi < SANDBOX_LANDLOCK_MIN_ABI)
		return -EOPNOTSUPP;
	if (abi >= FS_RESOLVE_UNIX_ABI)
		mask |= FS_RESOLVE_UNIX;
	*handled = mask;
	return 0;
}

uint64_t sandbox_paths_access(unsigned int rights, bool is_dir)
{
	uint64_t allowed = 0;

	if (rights & SANDBOX_PATH_READ)
		allowed |= is_dir ? FS_READ_FILE | FS_READ_DIR : FS_READ_FILE;
	if (rights & SANDBOX_PATH_WRITE)
		allowed |= FS_WRITE_FILE;
	if (rights & SANDBOX_PATH_DEVICE)
		allowed |= FS_IOCTL_DEV;
	if (rights & SANDBOX_PATH_REMOVE)
		allowed |= FS_REMOVE_FILE;
	if (rights & SANDBOX_PATH_CONNECT)
		allowed |= FS_RESOLVE_UNIX;
	return allowed;
}

uint64_t sandbox_paths_grant(unsigned int rights, bool is_dir, uint64_t handled)
{
	return sandbox_paths_access(rights, is_dir) & handled;
}

bool sandbox_paths_args_ok(const struct sandbox_path_rule *rules, size_t count)
{
	return count <= SANDBOX_MAX_PATH_RULES && (rules || !count);
}

int sandbox_paths_check(const struct sandbox_path_rule *rules, size_t count,
			const bool *is_dir)
{
	if (!sandbox_paths_args_ok(rules, count))
		return -EINVAL;
	for (size_t i = 0; i < count; i++) {
		unsigned int rights = rules[i].rights;

		if (!rights || (rights & ~ALL_RIGHTS))
			return -EINVAL;
		if (!is_dir[i] && (rights & SANDBOX_PATH_REMOVE))
			return -EINVAL;
	}
	return 0;
}
