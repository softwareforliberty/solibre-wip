#include "sys/privileges.h"

#include <linux/capability.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstdint>
#include <optional>

// The PR_ constants come from <sys/prctl.h>, through <linux/prctl.h> on glibc
// and by themselves on musl, which cannot take both headers.
// NOLINTBEGIN(misc-include-cleaner)
namespace solibre::display {

namespace {

PrivilegeError Failure(const char *what) { return PrivilegeError{what, errno}; }

// Drops capability 0, 1, 2... from the bounding set until the kernel says the
// number is not one it has (EINVAL).
std::optional<PrivilegeError> DropBoundingSet() {
  for (std::uint64_t capability = 0;; ++capability) {
    // prctl is variadic in its C declaration.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
    if (::prctl(PR_CAPBSET_DROP, capability, 0, 0, 0) != 0) {
      return errno == EINVAL ? std::nullopt
                             : std::optional(Failure("PR_CAPBSET_DROP"));
    }
  }
}

// Empties the permitted, effective and inheritable sets. musl has no wrapper
// for capset, so this is the system call itself.
std::optional<PrivilegeError> EmptyCapabilitySets() {
  __user_cap_header_struct header{};
  header.version = _LINUX_CAPABILITY_VERSION_3;
  std::array<__user_cap_data_struct, _LINUX_CAPABILITY_U32S_3> data{};
  // syscall is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  if (::syscall(SYS_capset, &header, data.data()) != 0) {
    return Failure("capset");
  }
  return std::nullopt;
}

}  // namespace

std::optional<PrivilegeError> DropPrivileges() {
  // prctl is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  if (::prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0) {
    return Failure("PR_SET_NO_NEW_PRIVS");
  }
  if (const std::optional<PrivilegeError> error = DropBoundingSet()) {
    return error;
  }
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  if (::prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_CLEAR_ALL, 0, 0, 0) != 0) {
    return Failure("PR_CAP_AMBIENT_CLEAR_ALL");
  }
  return EmptyCapabilitySets();
}

}  // namespace solibre::display
// NOLINTEND(misc-include-cleaner)
