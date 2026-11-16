/* Covers: process-identities R10, R11, R12; scene-workers R56 */
#include <errno.h>
#include <string.h>

#include <linux/audit.h>

#include "../../../src/org.solibre.sandbox/core/filter.h"
#include "../../support/check.h"
#include "../bpf_run.h"

#define ALLOW SECCOMP_RET_ALLOW
#define KILL SECCOMP_RET_KILL_PROCESS
#define ERRNO(e) (SECCOMP_RET_ERRNO | (e))
#define X32_BIT 0x40000000u
#define FILL 0xAA
#define LIMIT 4095

struct built {
	struct sock_filter prog[SANDBOX_FILTER_MAX_INSNS];
	unsigned short len;
};

static void blank(struct built *b)
{
	memset(b, FILL, sizeof(*b));
}

static int build(struct built *b, const struct sandbox_rule *rules, size_t n,
		 uint32_t arch)
{
	blank(b);
	return sandbox_filter_build(rules, n, arch, b->prog, &b->len);
}

/* Whether the build left the program and its length as they were. */
static int untouched(const struct built *b)
{
	struct built fresh;

	blank(&fresh);
	return memcmp(b, &fresh, sizeof(fresh)) == 0;
}

static uint32_t run(const struct built *b, uint32_t nr, uint32_t arch)
{
	return bpf_run(b->prog, b->len, nr, arch);
}

/* Builds a list R12 rejects and checks it wrote nothing. */
static void rejected(const struct sandbox_rule *rules, size_t n)
{
	struct built b;

	CHECK(build(&b, rules, n, AUDIT_ARCH_X86_64) == -EINVAL);
	CHECK(untouched(&b));
}

static int build_args(struct built *b, const struct sandbox_rule *rules,
		      size_t n, const struct sandbox_arg_rule *args,
		      size_t arg_count)
{
	blank(b);
	return sandbox_filter_build_args(rules, n, args, arg_count,
					 AUDIT_ARCH_X86_64, b->prog, &b->len);
}

static uint32_t run_arg(const struct built *b, uint32_t nr, unsigned arg,
			uint64_t value)
{
	uint64_t args[6] = { 0 };

	args[arg] = value;
	return bpf_run_args(b->prog, b->len, nr, AUDIT_ARCH_X86_64, args);
}

static void rejects_every_bad_list_and_writes_nothing(void)
{
	static const struct sandbox_rule negative_call[] = { { -1, 0 } };
	static const struct sandbox_rule high_call[] = { { LIMIT + 1, 0 } };
	static const struct sandbox_rule negative_err[] = { { 1, -1 } };
	static const struct sandbox_rule high_err[] = { { 1, LIMIT + 1 } };
	static const struct sandbox_rule twice[] = { { 1, 0 },
						     { 2, 0 },
						     { 1, ENOSYS } };
	static struct sandbox_rule many[SANDBOX_MAX_RULES + 1];

	for (int i = 0; i <= SANDBOX_MAX_RULES; i++)
		many[i].syscall = i;
	rejected(NULL, 1);
	rejected(many, SANDBOX_MAX_RULES + 1);
	rejected(negative_call, 1);
	rejected(high_call, 1);
	rejected(negative_err, 1);
	rejected(high_err, 1);
	rejected(twice, 3);
}

static void judges_only_the_first_count_rules(void)
{
	static const struct sandbox_rule twice[] = { { 1, 0 },
						     { 2, 0 },
						     { 1, ENOSYS } };
	struct built b;

	CHECK(build(&b, twice, 2, AUDIT_ARCH_X86_64) == 0);
	CHECK(build(&b, twice, 1, AUDIT_ARCH_X86_64) == 0);
}

static void accepts_the_edges(void)
{
	static const struct sandbox_rule edges[] = { { 0, 0 },
						     { LIMIT, LIMIT } };
	static struct sandbox_rule full[SANDBOX_MAX_RULES];
	struct built b;

	CHECK(build(&b, edges, 2, AUDIT_ARCH_X86_64) == 0);
	CHECK(run(&b, 0, AUDIT_ARCH_X86_64) == ALLOW);
	CHECK(run(&b, LIMIT, AUDIT_ARCH_X86_64) == ERRNO(LIMIT));
	for (int i = 0; i < SANDBOX_MAX_RULES; i++)
		full[i].syscall = i;
	CHECK(build(&b, full, SANDBOX_MAX_RULES, AUDIT_ARCH_X86_64) == 0);
	CHECK(b.len == 5 + 2 * SANDBOX_MAX_RULES);
	CHECK(run(&b, SANDBOX_MAX_RULES - 1, AUDIT_ARCH_X86_64) == ALLOW);
	CHECK(run(&b, SANDBOX_MAX_RULES, AUDIT_ARCH_X86_64) == KILL);
}

static void a_count_of_zero_kills_every_call(void)
{
	struct built b;

	CHECK(build(&b, NULL, 0, AUDIT_ARCH_X86_64) == 0);
	CHECK(run(&b, 0, AUDIT_ARCH_X86_64) == KILL);
	CHECK(run(&b, 39, AUDIT_ARCH_X86_64) == KILL);
}

static void decides_each_call_for_either_architecture(uint32_t arch,
						      uint32_t other)
{
	static const struct sandbox_rule rules[] = { { 39, 0 },
						     { 110, ENOSYS },
						     { 7, EPERM } };
	struct built b;

	CHECK(build(&b, rules, 3, arch) == 0);
	CHECK(run(&b, 39, arch) == ALLOW);
	CHECK(run(&b, 110, arch) == ERRNO(ENOSYS));
	CHECK(run(&b, 7, arch) == ERRNO(EPERM));
	CHECK(run(&b, 40, arch) == KILL);
	/* Another architecture is killed whatever the rules say. */
	CHECK(run(&b, 39, other) == KILL);
	CHECK(run(&b, 110, other) == KILL);
	/* So is an x32 number, which equals no rule. */
	CHECK(run(&b, 39 | X32_BIT, arch) == KILL);
	CHECK(run(&b, 110 | X32_BIT, arch) == KILL);
}

static void an_argument_rule_compares_both_halves(void)
{
	static const struct sandbox_rule rules[] = { { 39, 0 },
						     { 72, 0 },
						     { 110, 0 } };
	static const unsigned long values[] = { 10, 0x100000001ul };
	static const struct sandbox_arg_rule arg[] = { { 72, 1, 2, values } };
	struct built b;

	CHECK(build_args(&b, rules, 3, arg, 1) == 0);
	CHECK(run_arg(&b, 72, 1, 10) == ALLOW);
	CHECK(run_arg(&b, 72, 1, 0x100000001ul) == ALLOW);
	CHECK(run_arg(&b, 72, 1, 0x100000000ul) == KILL); /* low half 0 */
	CHECK(run_arg(&b, 72, 1, 0x200000001ul) == KILL); /* high half 2 */
	CHECK(run_arg(&b, 72, 1, 11) == KILL);
	CHECK(run_arg(&b, 72, 0, 10) == KILL); /* another argument */
	/* The calls around the ruled one are still decided by their rules. */
	CHECK(run(&b, 39, AUDIT_ARCH_X86_64) == ALLOW);
	CHECK(run(&b, 110, AUDIT_ARCH_X86_64) == ALLOW);
	CHECK(run(&b, 40, AUDIT_ARCH_X86_64) == KILL);
}

static void an_argument_rule_reads_the_argument_it_names(void)
{
	static const struct sandbox_rule rules[] = { { 72, 0 } };
	static const unsigned long values[] = { 0x500000007ul };
	struct sandbox_arg_rule arg = { 72, 0, 1, values };
	struct built b;

	for (unsigned i = 0; i < SANDBOX_MAX_ARGS; i++) {
		arg.arg = i;
		CHECK(build_args(&b, rules, 1, &arg, 1) == 0);
		for (unsigned j = 0; j < SANDBOX_MAX_ARGS; j++)
			CHECK(run_arg(&b, 72, j, 0x500000007ul) ==
			      (i == j ? ALLOW : KILL));
	}
}

static void the_largest_argument_rules_decide_every_value(void)
{
	static const struct sandbox_rule rules[] = {
		{ 70, 0 }, { 71, 0 }, { 72, 0 }, { 73, 0 }, { 74, 0 },
		{ 75, 0 }, { 76, 0 }, { 77, 0 }, { 78, 0 }
	};
	static unsigned long values[SANDBOX_MAX_ARG_RULES]
				   [SANDBOX_MAX_ARG_VALUES];
	static struct sandbox_arg_rule arg[SANDBOX_MAX_ARG_RULES];
	struct built b;

	for (unsigned i = 0; i < SANDBOX_MAX_ARG_RULES; i++) {
		for (unsigned j = 0; j < SANDBOX_MAX_ARG_VALUES; j++)
			values[i][j] = (i + 1) * 1000ul + j;
		arg[i] = (struct sandbox_arg_rule){ 70 + (int)i, i % 6,
						    SANDBOX_MAX_ARG_VALUES,
						    values[i] };
	}
	CHECK(build_args(&b, rules, 9, arg, SANDBOX_MAX_ARG_RULES) == 0);
	CHECK(b.len <= SANDBOX_FILTER_MAX_INSNS);
	for (unsigned i = 0; i < SANDBOX_MAX_ARG_RULES; i++) {
		for (unsigned j = 0; j < SANDBOX_MAX_ARG_VALUES; j++) {
			CHECK(run_arg(&b, 70 + i, i % 6, values[i][j]) ==
			      ALLOW);
			CHECK(run_arg(&b, 70 + i, i % 6, values[i][j] + 16) ==
			      KILL);
		}
	}
	CHECK(run(&b, 78, AUDIT_ARCH_X86_64) == ALLOW); /* after them all */
}

static void rejects_every_bad_argument_rule_and_writes_nothing(void)
{
	static const struct sandbox_rule rules[] = { { 72, 0 },
						     { 39, ENOSYS } };
	static const unsigned long values[SANDBOX_MAX_ARG_VALUES + 1] = { 1 };
	static const struct sandbox_arg_rule failing[] = { { 39, 0, 1,
							     values } };
	static const struct sandbox_arg_rule unlisted[] = { { 5, 0, 1,
							      values } };
	static const struct sandbox_arg_rule high_arg[] = { { 72, 6, 1,
							      values } };
	static const struct sandbox_arg_rule none[] = { { 72, 0, 0, values } };
	static const struct sandbox_arg_rule many_values[] = {
		{ 72, 0, SANDBOX_MAX_ARG_VALUES + 1, values }
	};
	static const struct sandbox_arg_rule null_values[] = { { 72, 0, 1,
								 NULL } };
	static const struct sandbox_arg_rule twice[] = { { 72, 0, 1, values },
							 { 72, 1, 1, values } };
	static const struct sandbox_rule many_rules[] = {
		{ 1, 0 }, { 2, 0 }, { 3, 0 }, { 4, 0 }, { 5, 0 },
		{ 6, 0 }, { 7, 0 }, { 8, 0 }, { 9, 0 }
	};
	static struct sandbox_arg_rule too_many[SANDBOX_MAX_ARG_RULES + 1];
	struct built b;

	for (unsigned i = 0; i <= SANDBOX_MAX_ARG_RULES; i++)
		too_many[i] =
			(struct sandbox_arg_rule){ 1 + (int)i, 0, 1, values };
	CHECK(build_args(&b, rules, 2, failing, 1) == -EINVAL);
	CHECK(untouched(&b));
	CHECK(build_args(&b, rules, 2, unlisted, 1) == -EINVAL);
	CHECK(untouched(&b));
	CHECK(build_args(&b, rules, 2, high_arg, 1) == -EINVAL);
	CHECK(untouched(&b));
	CHECK(build_args(&b, rules, 2, none, 1) == -EINVAL);
	CHECK(untouched(&b));
	CHECK(build_args(&b, rules, 2, many_values, 1) == -EINVAL);
	CHECK(untouched(&b));
	CHECK(build_args(&b, rules, 2, null_values, 1) == -EINVAL);
	CHECK(untouched(&b));
	CHECK(build_args(&b, rules, 2, twice, 2) == -EINVAL);
	CHECK(untouched(&b));
	CHECK(build_args(&b, rules, 2, NULL, 1) == -EINVAL);
	CHECK(untouched(&b));
	CHECK(build_args(&b, many_rules, 9, too_many,
			 SANDBOX_MAX_ARG_RULES + 1) == -EINVAL);
	CHECK(untouched(&b));
	/* A bad plain list is still refused when the argument rules are fine. */
	CHECK(build_args(&b, NULL, 1, NULL, 0) == -EINVAL);
	CHECK(untouched(&b));
}

int main(void)
{
	an_argument_rule_compares_both_halves();
	an_argument_rule_reads_the_argument_it_names();
	the_largest_argument_rules_decide_every_value();
	rejects_every_bad_argument_rule_and_writes_nothing();
	rejects_every_bad_list_and_writes_nothing();
	judges_only_the_first_count_rules();
	accepts_the_edges();
	a_count_of_zero_kills_every_call();
	decides_each_call_for_either_architecture(AUDIT_ARCH_X86_64,
						  AUDIT_ARCH_AARCH64);
	decides_each_call_for_either_architecture(AUDIT_ARCH_AARCH64,
						  AUDIT_ARCH_X86_64);
	return check_status();
}
