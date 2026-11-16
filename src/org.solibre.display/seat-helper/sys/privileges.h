// The helper gives up everything root could do once it has made the runtime
// folder and bound its socket (R8, R15): no new privileges, and no capability
// but CAP_SETUID and CAP_SETGID, which are permitted and effective.
#ifndef SOLIBRE_DISPLAY_SEAT_HELPER_SYS_PRIVILEGES_H_
#define SOLIBRE_DISPLAY_SEAT_HELPER_SYS_PRIVILEGES_H_

#include <optional>
#include <string>

namespace solibre::display {

/// What failed in `DropPrivileges`, and its errno.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value.
struct PrivilegeError {
  std::string what;
  int error = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Sets `no_new_privs`, drops every capability from the bounding set (until the
/// kernel refuses one it does not have), clears the ambient set, and then,
/// with `capset`, leaves CAP_SETUID and CAP_SETGID alone in the permitted and
/// effective sets and empties the inheritable set. Gives the step that failed,
/// or nothing.
[[nodiscard]] std::optional<PrivilegeError> DropPrivileges();

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SEAT_HELPER_SYS_PRIVILEGES_H_
