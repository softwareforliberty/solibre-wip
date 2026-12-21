/*
 * Sandbox: drops the calling process to a fixed allow-list of system calls
 * with a seccomp filter. Link libsandbox.a and include this header.
 */
#ifndef SANDBOX_H
#define SANDBOX_H

#include <stddef.h>

#if !defined(__x86_64__) && !defined(__aarch64__)
/* cppcheck-suppress preprocessorErrorDirective */
#error "org.solibre.sandbox supports only x86-64 and aarch64"
#endif

/* The argument rules compare the low and the high word of seccomp_data.args
 * at their little-endian offsets, and arm64 reports the same architecture for
 * a big-endian task, so the filter would compare the wrong words there. */
#if !defined(__BYTE_ORDER__) || __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
/* cppcheck-suppress preprocessorErrorDirective */
#error "org.solibre.sandbox reads seccomp_data.args as little-endian"
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define SANDBOX_MAX_RULES 512
#define SANDBOX_MAX_ARG_RULES 8
#define SANDBOX_MAX_ARG_VALUES 16
#define SANDBOX_MAX_ARGS 6 /* the arguments of a system call */

/* A caller that drops the result of sandbox_enter() runs unconfined. */
#if defined(__GNUC__)
#define SANDBOX_MUST_USE __attribute__((warn_unused_result))
#else
#define SANDBOX_MUST_USE
#endif

/**
 * struct sandbox_rule - What happens to one system call.
 * @syscall: A SYS_* number of the native architecture, 0 to 4095.
 * @err: 0 to allow the call, or the errno (1 to 4095) it fails with.
 */
struct sandbox_rule {
	int syscall;
	int err;
};

/**
 * struct sandbox_arg_rule - The values one argument of an allowed call may hold.
 * @syscall: A call that also has a rule with err 0.
 * @arg: Which argument, 0 to 5.
 * @count: How many values, 1 to SANDBOX_MAX_ARG_VALUES.
 * @values: The values. The call is killed when the argument equals none of
 *   them; both 32-bit halves of the argument are compared.
 */
struct sandbox_arg_rule {
	int syscall;
	unsigned int arg;
	size_t count;
	const unsigned long *values;
};

/**
 * sandbox_enter() - Limit every thread of the process to the listed calls.
 * @rules: The calls to allow or fail; may be NULL when @count is 0.
 * @count: How many rules, up to SANDBOX_MAX_RULES.
 *
 * Sets no_new_privs, then installs one seccomp filter on every thread. Any
 * call not listed, any call of another architecture and any x32 call kills
 * the whole process with SIGSYS. A second call only narrows the first. May
 * be called from any thread; uses about 8 KiB of the caller's stack.
 *
 * Return: 0, or a negative errno: -EINVAL for a bad list (nothing changed),
 * -ESRCH when another thread has a filter this one lacks, or the kernel's.
 */
int sandbox_enter(const struct sandbox_rule *rules,
		  size_t count) SANDBOX_MUST_USE;

/**
 * sandbox_enter_args() - sandbox_enter() with argument rules.
 * @rules: As sandbox_enter().
 * @count: As sandbox_enter().
 * @arg_rules: Up to SANDBOX_MAX_ARG_RULES, at most one for each call; may be
 *   NULL when @arg_count is 0.
 * @arg_count: How many.
 *
 * A call with an argument rule runs only when that argument holds one of the
 * rule's values, and is otherwise killed with SIGSYS like an unlisted call.
 * Uses about 16 KiB of the caller's stack.
 *
 * Return: As sandbox_enter(); -EINVAL also for a bad argument rule.
 */
int sandbox_enter_args(const struct sandbox_rule *rules, size_t count,
		       const struct sandbox_arg_rule *arg_rules,
		       size_t arg_count) SANDBOX_MUST_USE;

#define SANDBOX_MAX_PATH_RULES 8
#define SANDBOX_PATH_READ 0x1U	   /* read files; list folders */
#define SANDBOX_PATH_WRITE 0x2U	   /* write files */
#define SANDBOX_PATH_DEVICE 0x4U   /* ioctl on device files */
#define SANDBOX_PATH_REMOVE 0x8U   /* remove a file from a folder */
#define SANDBOX_PATH_CONNECT 0x10U /* connect to a pathname unix socket */

/**
 * struct sandbox_path_rule - What may be done to one file or folder.
 * @fd: An open descriptor (O_PATH will do) of a folder or a file.
 * @rights: SANDBOX_PATH_* bits, allowed on the file, or on everything
 *   beneath the folder. SANDBOX_PATH_REMOVE is for a folder alone.
 */
struct sandbox_path_rule {
	int fd;
	unsigned int rights;
};

/**
 * sandbox_restrict_paths() - Limit the process's file access to the rules.
 * @rules: The rules; may be NULL when @count is 0.
 * @count: How many, up to SANDBOX_MAX_PATH_RULES.
 *
 * Sets no_new_privs, then restricts the calling thread, and every thread and
 * process it starts later, with a Landlock ruleset that handles every
 * filesystem right of the running kernel's ABI. Any access no rule allows
 * fails with EACCES. A second call only narrows the first.
 *
 * Return: 0, or a negative errno, changing nothing: -EINVAL for a bad list,
 * -EBADF for a closed descriptor, -EOPNOTSUPP when Landlock is missing,
 * disabled or older than ABI 5.
 */
int sandbox_restrict_paths(const struct sandbox_path_rule *rules,
			   size_t count) SANDBOX_MUST_USE;

#ifdef __cplusplus
}
#endif

#endif /* SANDBOX_H */
