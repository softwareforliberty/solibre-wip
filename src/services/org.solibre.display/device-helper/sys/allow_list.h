// The calls the device helper makes once sandboxed, and the classes R6
// forbids. Constants only: the sandbox's own header is included here and in
// `sandbox.cc` alone.
#ifndef SOLIBRE_DISPLAY_DEVICE_HELPER_SYS_ALLOW_LIST_H_
#define SOLIBRE_DISPLAY_DEVICE_HELPER_SYS_ALLOW_LIST_H_

#include <drm/drm.h>
#include <linux/input.h>
// jscpd:ignore-start (the worker has its own allow-list with the same
// scaffolding: each sandboxed binary keeps its own list)
#include <sandbox.h>
#include <sys/syscall.h>

#include <array>
#include <span>
#include <type_traits>

namespace solibre::display {

using ArgValue =
    std::remove_cv_t<std::remove_pointer_t<decltype(sandbox_arg_rule::values)>>;

namespace allow_list_detail {

/// A rule's `err` that allows the call.
inline constexpr int kAllow = 0;

// Each call is one the helper makes once sandboxed: the loop (poll, accept,
// the peer's uid, receive, send, shutdown), device opens and the lookup that
// precedes them, the take-back, a line on stderr, the removal of its socket,
// the allocator's memory and the exit. A table of {syscall, err} pairs.
// NOLINTBEGIN(modernize-use-designated-initializers)
inline constexpr auto kCalls = std::to_array<sandbox_rule>({
    {SYS_read, kAllow},         {SYS_write, kAllow},
    {SYS_writev, kAllow},       {SYS_close, kAllow},
// jscpd:ignore-end
#ifdef SYS_poll
    {SYS_poll, kAllow},
#endif
    {SYS_ppoll, kAllow},        {SYS_listen, kAllow},
    {SYS_accept4, kAllow},      {SYS_getsockopt, kAllow},
    {SYS_recvmsg, kAllow},      {SYS_sendmsg, kAllow},
    {SYS_shutdown, kAllow},     {SYS_openat, kAllow},
    {SYS_openat2, kAllow},      {SYS_newfstatat, kAllow},
    {SYS_fstat, kAllow},        {SYS_readlinkat, kAllow},
    {SYS_unlinkat, kAllow},
#ifdef SYS_unlink
    {SYS_unlink, kAllow},
#endif
    {SYS_ioctl, kAllow},        {SYS_brk, kAllow},
    {SYS_mmap, kAllow},         {SYS_munmap, kAllow},
    {SYS_mremap, kAllow},       {SYS_madvise, kAllow},
    {SYS_exit, kAllow},         {SYS_exit_group, kAllow},
    {SYS_rt_sigreturn, kAllow},
});
// NOLINTEND(modernize-use-designated-initializers)

// `ioctl` runs only to take a device back (R6); the request is the second
// argument.
inline constexpr std::array<ArgValue, 2> kTakeBackRequests{
    static_cast<ArgValue>(EVIOCREVOKE),
    static_cast<ArgValue>(DRM_IOCTL_DROP_MASTER)};
inline constexpr unsigned kRequestArgument = 1;
inline constexpr auto kRules = std::to_array<sandbox_arg_rule>({
    {.syscall = SYS_ioctl,
     .arg = kRequestArgument,
     .count = kTakeBackRequests.size(),
     .values = kTakeBackRequests.data()},
});

// The calls R6 says the list holds none of. Some exist on one architecture
// only (aarch64 has no `fork`, `vfork`, `chown`, `chmod` or `lchown`).
inline constexpr auto kClasses = std::to_array<int>({
    // Signals another process, or traces or reads another's memory.
    SYS_kill,
    SYS_tkill,
    SYS_tgkill,
    SYS_pidfd_send_signal,
    SYS_rt_sigqueueinfo,
    SYS_rt_tgsigqueueinfo,
    SYS_ptrace,
    SYS_process_vm_readv,
    SYS_process_vm_writev,
    SYS_pidfd_getfd,
// Changes a file's owner or mode.
#ifdef SYS_chown
    SYS_chown,
#endif
#ifdef SYS_lchown
    SYS_lchown,
#endif
#ifdef SYS_chmod
    SYS_chmod,
#endif
    SYS_fchown,
    SYS_fchownat,
    SYS_fchmod,
    SYS_fchmodat,
    SYS_fchmodat2,
// Starts a process or runs a program.
#ifdef SYS_fork
    SYS_fork,
#endif
#ifdef SYS_vfork
    SYS_vfork,
#endif
    SYS_clone,
    SYS_clone3,
    SYS_execve,
    SYS_execveat,
});

}  // namespace allow_list_detail

/// The allow-list: every call the sandboxed device helper makes (R6).
inline constexpr std::span<const sandbox_rule> kAllowList =
    allow_list_detail::kCalls;

/// The argument rules: `ioctl` runs only with `EVIOCREVOKE` and
/// `DRM_IOCTL_DROP_MASTER` (R6).
inline constexpr std::span<const sandbox_arg_rule> kArgRules =
    allow_list_detail::kRules;

/// The calls R6 forbids, as `SYS_*` numbers, so a test can check that the list
/// and these don't meet.
inline constexpr std::span<const int> kForbidden = allow_list_detail::kClasses;

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DEVICE_HELPER_SYS_ALLOW_LIST_H_
