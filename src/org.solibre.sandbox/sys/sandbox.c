#include <errno.h>
#include <linux/seccomp.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include "../core/filter.h"
#include "../sandbox.h"
#include "arch.h"

/* Older kernel headers lack the flag; its value is part of the ABI. */
#ifndef SECCOMP_FILTER_FLAG_TSYNC_ESRCH
#define SECCOMP_FILTER_FLAG_TSYNC_ESRCH (1UL << 4)
#endif

int sandbox_enter(const struct sandbox_rule *rules, size_t count)
{
	return sandbox_enter_args(rules, count, NULL, 0);
}

int sandbox_enter_args(const struct sandbox_rule *rules, size_t count,
		       const struct sandbox_arg_rule *arg_rules,
		       size_t arg_count)
{
	struct sock_filter insns[SANDBOX_FILTER_MAX_INSNS];
	struct sock_fprog prog = { .filter = insns };
	int err = sandbox_filter_build_args(rules, count, arg_rules, arg_count,
					    ARCH_AUDIT, insns, &prog.len);

	if (err)
		return err;
	if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) < 0)
		return -errno;
	if (syscall(SYS_seccomp, SECCOMP_SET_MODE_FILTER,
		    SECCOMP_FILTER_FLAG_TSYNC | SECCOMP_FILTER_FLAG_TSYNC_ESRCH,
		    &prog) < 0)
		return -errno;
	return 0;
}
