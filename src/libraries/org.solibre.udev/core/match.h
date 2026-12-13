// The filters of an enumeration and of a monitor (R22, R23), and the
// subsystem-and-devtype test they share with a parent lookup.
#ifndef SOLIBRE_UDEV_CORE_MATCH_H_
#define SOLIBRE_UDEV_CORE_MATCH_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace solibre::udev {

/// Whether a device of `subsystem` and `devtype` is of the `wanted_subsystem`
/// and, when `wanted_devtype` has a value, of that devtype. Without one, any
/// devtype matches. The monitor's filters and the parent lookup of
/// `udev_device_get_parent_with_subsystem_devtype` both apply it.
[[nodiscard]] bool MatchesSubsystemAndDevtype(
    std::string_view subsystem, std::string_view devtype,
    std::string_view wanted_subsystem,
    std::optional<std::string_view> wanted_devtype);

/// The matches of an enumeration. A device matches when it matches any
/// subsystem added and any sysname pattern added; with none of a kind added,
/// every device matches that kind.
class DeviceFilter {
 public:
  /// Adds a subsystem, compared as it is.
  void AddSubsystem(std::string subsystem);

  /// Adds a sysname pattern, as `fnmatch(3)` reads it with no flags.
  void AddSysname(std::string pattern);

  [[nodiscard]] bool Matches(std::string_view subsystem,
                             std::string_view sysname) const;

 private:
  std::vector<std::string> subsystems_;
  std::vector<std::string> sysnames_;
};

/// The matches of a monitor. An event passes when it matches any subsystem and
/// devtype added, a missing devtype matching any, or when none is added.
class MonitorFilter {
 public:
  void Add(std::string subsystem, std::optional<std::string> devtype);

  [[nodiscard]] bool Matches(std::string_view subsystem,
                             std::string_view devtype) const;

 private:
  struct Entry {
    std::string subsystem;
    std::optional<std::string> devtype;
  };
  std::vector<Entry> entries_;
};

}  // namespace solibre::udev

#endif  // SOLIBRE_UDEV_CORE_MATCH_H_
