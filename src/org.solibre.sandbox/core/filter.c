#include <errno.h>
#include <linux/seccomp.h>
#include <stdbool.h>
#include <stddef.h>

#include "filter.h"

#define SYSCALL_LIMIT 4095 // the highest number or errno a rule may hold
#define NR_OFFSET offsetof(struct seccomp_data, nr)
#define ARCH_OFFSET offsetof(struct seccomp_data, arch)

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

int sandbox_filter_build(const struct sandbox_rule *rules, size_t count,
			 uint32_t arch, struct sock_filter *prog,
			 unsigned short *len)
{
	size_t n = 0;

	if (!rules_valid(rules, count))
		return -EINVAL;
	prog[n++] = load(ARCH_OFFSET);
	prog[n++] = skip_if_equal(arch);
	prog[n++] = result(SECCOMP_RET_KILL_PROCESS);
	prog[n++] = load(NR_OFFSET);
	for (size_t i = 0; i < count; i++) {
		uint32_t action =
			rules[i].err == 0 ?
				SECCOMP_RET_ALLOW :
				SECCOMP_RET_ERRNO | (uint32_t)rules[i].err;

		prog[n++] = next_if_equal((uint32_t)rules[i].syscall);
		prog[n++] = result(action);
	}
	prog[n++] = result(SECCOMP_RET_KILL_PROCESS);
	*len = (unsigned short)n;
	return 0;
}
