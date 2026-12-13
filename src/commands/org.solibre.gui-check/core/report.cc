// The lines a child sends its parent: devices and hotplug events.
#include "report.h"

#include <cstddef>
#include <expected>
#include <string>
#include <string_view>

#include "lines.h"
#include "values.h"

namespace solibre::gui_check {
namespace {

constexpr std::string_view kDevicePrefix = "device ";
constexpr std::string_view kAddPrefix = "add ";
constexpr std::string_view kRemovePrefix = "remove ";
constexpr std::string_view kReceiving = "receiving";
constexpr char kSeparator = ' ';

// Removes and returns the text up to the first separator, or all of `text`.
std::string_view TakeWord(std::string_view &text) {
  const std::size_t end = text.find(kSeparator);
  const std::string_view word = text.substr(0, end);
  text =
      end == std::string_view::npos ? std::string_view() : text.substr(end + 1);
  return word;
}

bool ApplyAdd(std::string_view fields, HotplugReport &report) {
  const std::string_view syspath = TakeWord(fields);
  const std::string_view flag = TakeWord(fields);
  if (syspath.empty() || (flag != "0" && flag != "1") || fields.empty()) {
    return false;
  }
  report.added_syspath = syspath;
  report.added_is_keyboard = flag == "1";
  report.added_parent_name = fields;
  return true;
}

}  // namespace

std::string FormatListedDevice(const ListedDevice &device) {
  std::string line(kDevicePrefix);
  line += device.devnode;
  for (const std::string &property : device.properties) {
    line += kSeparator;
    line += property;
  }
  return line;
}

std::expected<ListedDevice, std::string> ParseListedDevice(
    std::string_view line) {
  if (!line.starts_with(kDevicePrefix)) {
    return std::unexpected("not a device line");
  }
  line.remove_prefix(kDevicePrefix.size());
  ListedDevice device;
  device.devnode = TakeWord(line);
  if (device.devnode.empty()) {
    return std::unexpected("a device line without a devnode");
  }
  while (!line.empty()) {
    device.properties.emplace_back(TakeWord(line));
  }
  return device;
}

std::string FormatReceiving() { return std::string(kReceiving); }

std::string FormatAdd(std::string_view syspath, bool keyboard,
                      std::string_view parent_name) {
  std::string line(kAddPrefix);
  line += syspath;
  line += keyboard ? " 1 " : " 0 ";
  // A name with a newline would end the line and start one of its own.
  line += Escaped(parent_name);
  return line;
}

std::string FormatRemove(std::string_view syspath) {
  std::string line(kRemovePrefix);
  line += syspath;
  return line;
}

bool ApplyHotplugLine(std::string_view line, HotplugReport &report) {
  if (line == kReceiving) {
    report.receiving = true;
    return true;
  }
  if (line.starts_with(kAddPrefix)) {
    return ApplyAdd(line.substr(kAddPrefix.size()), report);
  }
  if (line.starts_with(kRemovePrefix) && line.size() > kRemovePrefix.size()) {
    report.removed_syspath = line.substr(kRemovePrefix.size());
    return true;
  }
  return false;
}

}  // namespace solibre::gui_check
