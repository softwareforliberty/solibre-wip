/*
 * The path rules' system side (R36). sandbox_restrict_paths() is declared in
 * sandbox.h; this header holds the one other call, for the tests.
 */
#ifndef SANDBOX_SYS_PATHS_H
#define SANDBOX_SYS_PATHS_H

#include <stdint.h>

/**
 * sandbox_paths_kernel_handled() - Every filesystem right the kernel accepts.
 * @handled: Receives the rights' bits, untouched on an error.
 *
 * The set of the running kernel's ABI from core/paths.c, widened one bit at a
 * time while the kernel accepts the wider set, so that a right newer than the
 * table is handled, and so denied, rather than left open.
 *
 * Return: 0, or a negative errno: -EOPNOTSUPP when Landlock is missing,
 * disabled or older than ABI 5.
 */
int sandbox_paths_kernel_handled(uint64_t *handled);

#endif /* SANDBOX_SYS_PATHS_H */
