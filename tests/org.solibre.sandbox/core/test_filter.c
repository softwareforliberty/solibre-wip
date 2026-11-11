/* Covers: process-identities R10, R11, R12 */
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

static void judges_the_whole_list_not_a_prefix(void)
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
	CHECK(b.len == SANDBOX_FILTER_MAX_INSNS);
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

int main(void)
{
	rejects_every_bad_list_and_writes_nothing();
	judges_the_whole_list_not_a_prefix();
	accepts_the_edges();
	a_count_of_zero_kills_every_call();
	decides_each_call_for_either_architecture(AUDIT_ARCH_X86_64,
						  AUDIT_ARCH_AARCH64);
	decides_each_call_for_either_architecture(AUDIT_ARCH_AARCH64,
						  AUDIT_ARCH_X86_64);
	return check_status();
}
