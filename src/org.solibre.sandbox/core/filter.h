/*
 * The seccomp filter program for a list of rules (R10 to R12): pure, no
 * system calls.
 */
#ifndef SANDBOX_CORE_FILTER_H
#define SANDBOX_CORE_FILTER_H

#include <stddef.h>
#include <stdint.h>

#include <linux/filter.h>

#include "../sandbox.h"

#define SANDBOX_FILTER_MAX_INSNS (5 + 2 * SANDBOX_MAX_RULES)

/**
 * sandbox_filter_build() - Build the filter program for a list of rules.
 * @rules: The rules.
 * @count: How many.
 * @arch: The audit architecture the program accepts.
 * @prog: Receives at least SANDBOX_FILTER_MAX_INSNS instructions.
 * @len: Receives how many were written.
 *
 * Return: 0, or -EINVAL for a list R12 rejects, with nothing written.
 */
int sandbox_filter_build(const struct sandbox_rule *rules, size_t count,
			 uint32_t arch, struct sock_filter *prog,
			 unsigned short *len);

#endif /* SANDBOX_CORE_FILTER_H */
