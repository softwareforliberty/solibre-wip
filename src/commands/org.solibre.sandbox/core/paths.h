/*
 * The Landlock masks for a list of path rules (R36): pure, no system calls.
 */
#ifndef SANDBOX_CORE_PATHS_H
#define SANDBOX_CORE_PATHS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../sandbox.h"

/* The ABI that added the device ioctl right: the lowest this accepts. */
#define SANDBOX_LANDLOCK_MIN_ABI 5

/**
 * sandbox_paths_handled() - Every filesystem right an ABI version has.
 * @abi: Landlock's ABI version.
 * @handled: Receives the rights' bits; untouched on an error.
 *
 * Return: 0, or -EOPNOTSUPP for an ABI below SANDBOX_LANDLOCK_MIN_ABI.
 */
int sandbox_paths_handled(int abi, uint64_t *handled);

/**
 * sandbox_paths_access() - The Landlock rights one rule allows.
 * @rights: The rule's SANDBOX_PATH_* bits.
 * @is_dir: Whether the rule's descriptor is a folder.
 */
uint64_t sandbox_paths_access(unsigned int rights, bool is_dir);

/**
 * sandbox_paths_grant() - The Landlock rights one rule allows, less those a
 * ruleset does not handle.
 * @rights: The rule's SANDBOX_PATH_* bits.
 * @is_dir: Whether the rule's descriptor is a folder.
 * @handled: The rights the ruleset handles; the kernel refuses a rule that
 *   allows one it does not, so on an ABI below 9 the connect right is
 *   accepted and has no effect (R51).
 */
uint64_t sandbox_paths_grant(unsigned int rights, bool is_dir,
			     uint64_t handled);

/**
 * sandbox_paths_args_ok() - Whether a list's length and pointer are ones R36
 * takes.
 * @rules: The rules; may be NULL when @count is 0.
 * @count: How many: at most SANDBOX_MAX_PATH_RULES.
 */
bool sandbox_paths_args_ok(const struct sandbox_path_rule *rules, size_t count);

/**
 * sandbox_paths_check() - Whether a list is one R36 takes.
 * @rules: The rules; may be NULL when @count is 0.
 * @count: How many.
 * @is_dir: For each rule, whether its descriptor is a folder.
 *
 * Return: 0, or -EINVAL.
 */
int sandbox_paths_check(const struct sandbox_path_rule *rules, size_t count,
			const bool *is_dir);

#endif /* SANDBOX_CORE_PATHS_H */
