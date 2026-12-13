#include <errno.h>
#include <linux/seccomp.h>
#include <stdbool.h>
#include <stddef.h>

#include "filter.h"

#define SYSCALL_LIMIT 4095 // the highest number or errno a rule may hold
#define NR_OFFSET offsetof(struct seccomp_data, nr)
#define ARCH_OFFSET offsetof(struct seccomp_data, arch)
#define HALF_BITS 32
/* The seccomp data holds each argument as two words, low then high, on both
 * the architectures the sandbox supports. */
#define ARG_LOW_OFFSET(n) (offsetof(struct seccomp_data, args) + (n) * 8)
#define ARG_HIGH_OFFSET(n) (ARG_LOW_OFFSET(n) + 4)

/* A block's first jump skips all of its other instructions: the values' and
 * the kill. Its distance is a jump's `jf`, which is a byte. */
#define ARG_BLOCK_SKIP(values) (SANDBOX_ARG_INSNS_PER_VALUE * (values) + 1)
_Static_assert(ARG_BLOCK_SKIP(SANDBOX_MAX_ARG_VALUES) <= UINT8_MAX,
	       "an argument block's jump must fit a jump's jf");

static bool rule_valid(const struct sandbox_rule *rule)
{
	return rule->syscall >= 0 && rule->syscall <= SYSCALL_LIMIT &&
	       rule->err >= 0 && rule->err <= SYSCALL_LIMIT;
}

/* Whether no earlier rule names the same call as rule @i. */
static bool rule_unique(const struct sandbox_rule *rules, size_t i)
{
	for (size_t j = 0; j < i; j++) {
		if (rules[j].syscall == rules[i].syscall)
			return false;
	}
	return true;
}

static bool rules_valid(const struct sandbox_rule *rules, size_t count)
{
	if (count > SANDBOX_MAX_RULES || (rules == NULL && count != 0))
		return false;
	for (size_t i = 0; i < count; i++) {
		if (!rule_valid(&rules[i]) || !rule_unique(rules, i))
			return false;
	}
	return true;
}

/* Whether argument rule @r is well formed. */
static bool arg_rule_shaped(const struct sandbox_arg_rule *r)
{
	return r->arg < SANDBOX_MAX_ARGS && r->count >= 1 &&
	       r->count <= SANDBOX_MAX_ARG_VALUES && r->values != NULL;
}

/* Whether @rules has a rule for @syscall that allows it. */
static bool allows(const struct sandbox_rule *rules, size_t count, int syscall)
{
	for (size_t i = 0; i < count; i++) {
		if (rules[i].syscall == syscall && rules[i].err == 0)
			return true;
	}
	return false;
}

/* Whether no earlier argument rule names the same call as rule @i. */
static bool arg_rule_unique(const struct sandbox_arg_rule *arg_rules, size_t i)
{
	for (size_t j = 0; j < i; j++) {
		if (arg_rules[j].syscall == arg_rules[i].syscall)
			return false;
	}
	return true;
}

static bool arg_rules_valid(const struct sandbox_rule *rules, size_t count,
			    const struct sandbox_arg_rule *arg_rules,
			    size_t arg_count)
{
	if (arg_count > SANDBOX_MAX_ARG_RULES ||
	    (arg_rules == NULL && arg_count != 0))
		return false;
	for (size_t i = 0; i < arg_count; i++) {
		if (!arg_rule_shaped(&arg_rules[i]) ||
		    !allows(rules, count, arg_rules[i].syscall) ||
		    !arg_rule_unique(arg_rules, i))
			return false;
	}
	return true;
}

/* The argument rule for @syscall, or NULL. */
static const struct sandbox_arg_rule *
arg_rule_for(const struct sandbox_arg_rule *arg_rules, size_t arg_count,
	     int syscall)
{
	for (size_t i = 0; i < arg_count; i++) {
		if (arg_rules[i].syscall == syscall)
			return &arg_rules[i];
	}
	return NULL;
}

static struct sock_filter load(uint32_t offset)
{
	return (struct sock_filter)BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offset);
}

/* Skips the next instruction when the loaded word equals @value. */
static struct sock_filter skip_if_equal(uint32_t value)
{
	return (struct sock_filter)BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, value, 1,
					    0);
}

/* Runs the next instruction only when the loaded word equals @value. */
static struct sock_filter next_if_equal(uint32_t value)
{
	return (struct sock_filter)BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, value, 0,
					    1);
}

static struct sock_filter result(uint32_t action)
{
	return (struct sock_filter)BPF_STMT(BPF_RET | BPF_K, action);
}

/* Skips the next @n instructions unless the loaded word equals @value. */
static struct sock_filter skip_unless_equal(uint32_t value, size_t n)
{
	return (struct sock_filter)BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, value, 0,
					    (uint8_t)n);
}

/*
 * The block for a call that has an argument rule. When the call is another
 * the first jump leaves the block with the call number still loaded; when it
 * is this one, each value is compared in both halves, and the call is
 * killed when none matches.
 */
static size_t emit_arg_block(const struct sandbox_arg_rule *r,
			     struct sock_filter *prog)
{
	size_t n = 0;

	prog[n++] = skip_unless_equal((uint32_t)r->syscall,
				      ARG_BLOCK_SKIP(r->count));
	for (size_t i = 0; i < r->count; i++) {
		prog[n++] = load(ARG_LOW_OFFSET(r->arg));
		prog[n++] = skip_unless_equal((uint32_t)r->values[i], 3);
		prog[n++] = load(ARG_HIGH_OFFSET(r->arg));
		prog[n++] = skip_unless_equal(
			(uint32_t)((uint64_t)r->values[i] >> HALF_BITS), 1);
		prog[n++] = result(SECCOMP_RET_ALLOW);
	}
	prog[n++] = result(SECCOMP_RET_KILL_PROCESS);
	return n;
}

int sandbox_filter_build_args(const struct sandbox_rule *rules, size_t count,
			      const struct sandbox_arg_rule *arg_rules,
			      size_t arg_count, uint32_t arch,
			      struct sock_filter *prog, unsigned short *len)
{
	size_t n = 0;

	if (!rules_valid(rules, count) ||
	    !arg_rules_valid(rules, count, arg_rules, arg_count))
		return -EINVAL;
	prog[n++] = load(ARCH_OFFSET);
	prog[n++] = skip_if_equal(arch);
	prog[n++] = result(SECCOMP_RET_KILL_PROCESS);
	prog[n++] = load(NR_OFFSET);
	for (size_t i = 0; i < count; i++) {
		const struct sandbox_arg_rule *arg =
			arg_rule_for(arg_rules, arg_count, rules[i].syscall);
		uint32_t action =
			rules[i].err == 0 ?
				SECCOMP_RET_ALLOW :
				SECCOMP_RET_ERRNO | (uint32_t)rules[i].err;

		if (arg != NULL) {
			n += emit_arg_block(arg, &prog[n]);
			continue;
		}
		prog[n++] = next_if_equal((uint32_t)rules[i].syscall);
		prog[n++] = result(action);
	}
	prog[n++] = result(SECCOMP_RET_KILL_PROCESS);
	*len = (unsigned short)n;
	return 0;
}

int sandbox_filter_build(const struct sandbox_rule *rules, size_t count,
			 uint32_t arch, struct sock_filter *prog,
			 unsigned short *len)
{
	return sandbox_filter_build_args(rules, count, NULL, 0, arch, prog,
					 len);
}
