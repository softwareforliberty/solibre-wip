// The calls the worker makes once sandboxed, and the classes R21 forbids.
// Constants only: the sandbox's own header is included here and in
// `sandbox.cc` alone.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_ALLOW_LIST_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_ALLOW_LIST_H_

#include <fcntl.h>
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

// Each call is one the worker makes once sandboxed: the loop (epoll, receive,
// send, accept, the peer's uid), buffers (memfd, truncate, seals, map), the
// allocator's and FreeType's memory, a line on stderr, the clock and the exit.
// A table of {syscall, err} pairs.
// NOLINTBEGIN(modernize-use-designated-initializers)
inline constexpr auto kCalls = std::to_array<sandbox_rule>({
    {SYS_read, kAllow},         {SYS_write, kAllow},
    {SYS_writev, kAllow},       {SYS_close, kAllow},
    {SYS_fstat, kAllow},        {SYS_mmap, kAllow},
    {SYS_munmap, kAllow},       {SYS_mremap, kAllow},
    {SYS_mprotect, kAllow},     {SYS_madvise, kAllow},
    {SYS_brk, kAllow},          {SYS_recvmsg, kAllow},
    {SYS_sendmsg, kAllow},      {SYS_accept4, kAllow},
    {SYS_getsockopt, kAllow},   {SYS_epoll_pwait, kAllow},
    {SYS_epoll_ctl, kAllow},    {SYS_ppoll, kAllow},
    {SYS_memfd_create, kAllow}, {SYS_ftruncate, kAllow},
    {SYS_fcntl, kAllow},        {SYS_clock_gettime, kAllow},
    {SYS_exit, kAllow},         {SYS_exit_group, kAllow},
    {SYS_rt_sigreturn, kAllow},
});
// NOLINTEND(modernize-use-designated-initializers)

// `fcntl` runs only to read and add seals (R21), the one use the worker makes
// of it; the command is the second argument.
inline constexpr std::array<ArgValue, 2> kSealCommands{F_GET_SEALS,
                                                       F_ADD_SEALS};
inline constexpr unsigned kCommandArgument = 1;
inline constexpr auto kRules = std::to_array<sandbox_arg_rule>({
    {.syscall = SYS_fcntl,
     .arg = kCommandArgument,
     .count = kSealCommands.size(),
     .values = kSealCommands.data()},
});

// The calls R21 says the list holds none of. Some exist on one architecture
// only (aarch64 has no `open`, `fork` or `vfork`).
inline constexpr auto kClasses = std::to_array<int>({
// Opens a path.
#ifdef SYS_open
    SYS_open,
#endif
#ifdef SYS_creat
    SYS_creat,
#endif
    SYS_openat,
    SYS_openat2,
    SYS_open_by_handle_at,
    // Creates a socket other than by accepting.
    SYS_socket,
    SYS_socketpair,
// Creates a process or a thread.
#ifdef SYS_fork
    SYS_fork,
#endif
#ifdef SYS_vfork
    SYS_vfork,
#endif
    SYS_clone,
    SYS_clone3,
    // Executes a program.
    SYS_execve,
    SYS_execveat,
    // Connects or binds.
    SYS_connect,
    SYS_bind,
    SYS_listen,
    // Traces, signals another process, or reads or writes another's memory.
    SYS_ptrace,
    SYS_kill,
    SYS_tkill,
    SYS_tgkill,
    SYS_pidfd_send_signal,
    SYS_rt_sigqueueinfo,
    SYS_rt_tgsigqueueinfo,
    SYS_process_vm_readv,
    SYS_process_vm_writev,
    // No `ioctl`.
    SYS_ioctl,
});

}  // namespace allow_list_detail

/// The allow-list: every call the sandboxed worker makes (R21).
inline constexpr std::span<const sandbox_rule> kAllowList =
    allow_list_detail::kCalls;

/// The argument rules: `fcntl` runs only with `F_GET_SEALS` and `F_ADD_SEALS`
/// (R21, R56).
inline constexpr std::span<const sandbox_arg_rule> kArgRules =
    allow_list_detail::kRules;

/// The calls R21 forbids, as `SYS_*` numbers, so a test can check that the
/// list and these don't meet.
inline constexpr std::span<const int> kForbidden = allow_list_detail::kClasses;

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_ALLOW_LIST_H_
