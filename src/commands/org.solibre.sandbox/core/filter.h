/*
 * The seccomp filter program for a list of rules (R10 to R12): pure, no
 * system calls.
 */
#ifndef SANDBOX_CORE_FILTER_H
#define SANDBOX_CORE_FILTER_H

#include <linux/filter.h>
#include <stddef.h>
#include <stdint.h>

#include "../sandbox.h"

/*
 * The most instructions a program takes: the architecture check and the
 * final kill, two for each rule, and for each argument rule the longest
 * block (SANDBOX_ARG_BLOCK_INSNS), which replaces its call's two.
 */
#define SANDBOX_ARG_INSNS_PER_VALUE 5 /* two loads, two jumps, a return */
#define SANDBOX_ARG_BLOCK_INSNS(values) \
	(2 + SANDBOX_ARG_INSNS_PER_VALUE * (values))
#define SANDBOX_FILTER_MAX_INSNS     \
	(5 + 2 * SANDBOX_MAX_RULES + \
	 SANDBOX_MAX_ARG_RULES *     \
		 SANDBOX_ARG_BLOCK_INSNS(SANDBOX_MAX_ARG_VALUES))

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

/**
 * sandbox_filter_build_args() - As sandbox_filter_build(), with argument rules.
 * @arg_rules: The argument rules; each call needs a rule in @rules with err 0.
 * @arg_count: How many.
 *
 * Return: 0, or -EINVAL for a bad list or argument rule, with nothing
 * written.
 */
int sandbox_filter_build_args(const struct sandbox_rule *rules, size_t count,
			      const struct sandbox_arg_rule *arg_rules,
			      size_t arg_count, uint32_t arch,
			      struct sock_filter *prog, unsigned short *len);

#endif /* SANDBOX_CORE_FILTER_H */
