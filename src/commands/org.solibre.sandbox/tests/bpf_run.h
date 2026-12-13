/*
 * A test-side interpreter of the three opcodes the filter core emits: load
 * a word of the seccomp data, jump if equal, and return a constant. It
 * fails the test on any other, so the core can't grow an instruction
 * unseen.
 */
#ifndef BPF_RUN_H
#define BPF_RUN_H

#include <stdint.h>
#include <string.h>

#include <linux/filter.h>
#include <linux/seccomp.h>

#include "../../../../tests/support/check.h"

#define BPF_LOAD_WORD (BPF_LD | BPF_W | BPF_ABS)
#define BPF_JUMP_EQ (BPF_JMP | BPF_JEQ | BPF_K)
#define BPF_RETURN (BPF_RET | BPF_K)

/* Runs the program on a call of the given number, architecture and
 * arguments (NULL for six zeros). */
static inline uint32_t bpf_run_args(const struct sock_filter *prog,
				    unsigned len, uint32_t nr, uint32_t arch,
				    const uint64_t args[6])
{
	struct seccomp_data data = { .nr = (int)nr, .arch = arch };
	uint32_t acc = 0;
	unsigned pc = 0;

	if (args != NULL)
		memcpy(data.args, args, sizeof(data.args));

	while (pc < len) {
		const struct sock_filter *insn = &prog[pc++];

		if (insn->code == BPF_LOAD_WORD) {
			memcpy(&acc, (const char *)&data + insn->k,
			       sizeof(acc));
		} else if (insn->code == BPF_JUMP_EQ) {
			pc += acc == insn->k ? insn->jt : insn->jf;
		} else if (insn->code == BPF_RETURN) {
			return insn->k;
		} else {
			CHECK(!"an opcode the core should not emit");
			return 0;
		}
	}
	CHECK(!"the program ran off its end");
	return 0;
}

/* Runs the program on a call with all arguments 0. */
static inline uint32_t bpf_run(const struct sock_filter *prog, unsigned len,
			       uint32_t nr, uint32_t arch)
{
	return bpf_run_args(prog, len, nr, arch, NULL);
}

#endif /* BPF_RUN_H */
