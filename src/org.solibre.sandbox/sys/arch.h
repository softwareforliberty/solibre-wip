/* The native audit architecture: the one place that tests the architecture. */
#ifndef SANDBOX_SYS_ARCH_H
#define SANDBOX_SYS_ARCH_H

#include <linux/audit.h>

#if defined(__x86_64__)
#define ARCH_AUDIT AUDIT_ARCH_X86_64
#elif defined(__aarch64__)
#define ARCH_AUDIT AUDIT_ARCH_AARCH64
#endif

#endif /* SANDBOX_SYS_ARCH_H */
