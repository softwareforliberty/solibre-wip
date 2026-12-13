// A helper's capabilities and `no_new_privs`. A helper names the powers it
// keeps by `Power`, so no `main.cc` names a system constant.
#ifndef SOLIBRE_DISPLAY_HELPER_COMMON_SYS_CAPABILITIES_H_
#define SOLIBRE_DISPLAY_HELPER_COMMON_SYS_CAPABILITIES_H_

#include <optional>
#include <span>
#include <string>

namespace solibre::display {

struct PrivilegeError {
  std::string what;
  int error = 0;
};

/// The capabilities a helper may keep: `CAP_CHOWN`, `CAP_SETUID` and
/// `CAP_SETGID`.
enum class Power { kChown, kSetUid, kSetGid };

/// Empties the bounding, inheritable and ambient sets and sets the permitted
/// and effective sets to `powers`; an empty span empties all five. A
/// capability already out of the bounding set is skipped, so a second call
/// with none needs no `CAP_SETPCAP`.
[[nodiscard]] std::optional<PrivilegeError> KeepOnly(
    std::span<const Power> powers);

/// `PR_SET_NO_NEW_PRIVS`.
[[nodiscard]] std::optional<PrivilegeError> SetNoNewPrivs();

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_HELPER_COMMON_SYS_CAPABILITIES_H_
