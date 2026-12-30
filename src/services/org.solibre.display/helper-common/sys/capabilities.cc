#include "helper-common/sys/capabilities.h"

#include <linux/capability.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

// The PR_ constants come from <sys/prctl.h>, through <linux/prctl.h> on glibc
// and by themselves on musl, which cannot take both headers.
// NOLINTBEGIN(misc-include-cleaner)
namespace solibre::display {

namespace {

PrivilegeError Failure(const char *what) {
  return PrivilegeError{.what = what, .error = errno};
}

// Drops capability 0, 1, 2... from the bounding set until the kernel says the
// number is not one it has (EINVAL).
std::optional<PrivilegeError> DropBoundingSet() {
  for (std::uint64_t capability = 0;; ++capability) {
    // A set already emptied needs no CAP_SETPCAP to say so again.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
    const int held = ::prctl(PR_CAPBSET_READ, capability, 0, 0, 0);
    if (held < 0) {
      return errno == EINVAL ? std::nullopt
                             : std::optional(Failure("PR_CAPBSET_READ"));
    }
    if (held == 0) {
      continue;
    }
    // prctl is variadic in its C declaration.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
    if (::prctl(PR_CAPBSET_DROP, capability, 0, 0, 0) != 0) {
      return errno == EINVAL ? std::nullopt
                             : std::optional(Failure("PR_CAPBSET_DROP"));
    }
  }
}

// The kernel's number for each power, in the order of `Power`.
constexpr std::array<int, 3> kCapabilities{CAP_CHOWN, CAP_SETUID, CAP_SETGID};

// Sets the permitted and effective sets to `powers` and empties the
// inheritable set. musl has no wrapper for capset, so this is the system call
// itself.
std::optional<PrivilegeError> SetCapabilities(std::span<const Power> powers) {
  __user_cap_header_struct header{};
  header.version = _LINUX_CAPABILITY_VERSION_3;
  std::array<__user_cap_data_struct, _LINUX_CAPABILITY_U32S_3> data{};
  std::uint32_t kept = 0;
  for (const Power power : powers) {
    kept |= 1U << static_cast<unsigned>(
                kCapabilities.at(static_cast<std::size_t>(power)));
  }
  data.at(0).permitted = kept;
  data.at(0).effective = kept;
  // syscall is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  if (::syscall(SYS_capset, &header, data.data()) != 0) {
    return Failure("capset");
  }
  return std::nullopt;
}

}  // namespace

// Each helper's main.cc calls it, which the static analysis leaves out as an
// edge.
// cppcheck-suppress unusedFunction
std::optional<PrivilegeError> SetNoNewPrivs() {
  // prctl is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  if (::prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0) {
    return Failure("PR_SET_NO_NEW_PRIVS");
  }
  return std::nullopt;
}

// Each helper's main.cc calls it, which the static analysis leaves out as an
// edge.
// cppcheck-suppress unusedFunction
std::optional<PrivilegeError> KeepOnly(std::span<const Power> powers) {
  if (const std::optional<PrivilegeError> error = DropBoundingSet()) {
    return error;
  }
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  if (::prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_CLEAR_ALL, 0, 0, 0) != 0) {
    return Failure("PR_CAP_AMBIENT_CLEAR_ALL");
  }
  return SetCapabilities(powers);
}

}  // namespace solibre::display
// NOLINTEND(misc-include-cleaner)
