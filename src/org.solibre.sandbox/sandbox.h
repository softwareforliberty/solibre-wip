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

#ifdef __cplusplus
extern "C" {
#endif

#define SANDBOX_MAX_RULES 512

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

#ifdef __cplusplus
}
#endif

#endif /* SANDBOX_H */
