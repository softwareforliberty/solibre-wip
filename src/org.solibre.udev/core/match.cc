// The subsystem and sysname filters of an enumeration or a monitor.
#include "match.h"

#include <fnmatch.h>

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace solibre::udev {

bool MatchesSubsystemAndDevtype(
    std::string_view subsystem, std::string_view devtype,
    std::string_view wanted_subsystem,
    std::optional<std::string_view> wanted_devtype) {
  return subsystem == wanted_subsystem &&
         (!wanted_devtype || devtype == *wanted_devtype);
}

void DeviceFilter::AddSubsystem(std::string subsystem) {
  subsystems_.push_back(std::move(subsystem));
}

void DeviceFilter::AddSysname(std::string pattern) {
  sysnames_.push_back(std::move(pattern));
}

bool DeviceFilter::Matches(std::string_view subsystem,
                           std::string_view sysname) const {
  const bool subsystem_matches =
      subsystems_.empty() ||
      std::ranges::find(subsystems_, subsystem) != subsystems_.end();
  const std::string name(sysname);
  const bool sysname_matches =
      sysnames_.empty() ||
      std::ranges::any_of(sysnames_, [&name](const std::string &pattern) {
        return fnmatch(pattern.c_str(), name.c_str(), 0) == 0;
      });
  return subsystem_matches && sysname_matches;
}

void MonitorFilter::Add(std::string subsystem,
                        std::optional<std::string> devtype) {
  entries_.push_back(
      {.subsystem = std::move(subsystem), .devtype = std::move(devtype)});
}

bool MonitorFilter::Matches(std::string_view subsystem,
                            std::string_view devtype) const {
  if (entries_.empty()) {
    return true;
  }
  return std::ranges::any_of(entries_, [&](const Entry &entry) {
    return MatchesSubsystemAndDevtype(
        subsystem, devtype, entry.subsystem,
        entry.devtype ? std::optional<std::string_view>(*entry.devtype)
                      : std::nullopt);
  });
}

}  // namespace solibre::udev
