// Reads a device from its folder, its number, its parent or an event.
#include "device/device.h"

#include <cerrno>
#include <charconv>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "core/input_id.h"
#include "core/properties.h"
#include "core/syspath.h"
#include "core/uevent.h"
#include "device/context.h"

namespace solibre::udev {
namespace {

constexpr std::string_view kDevicesFolder = "devices";
constexpr std::string_view kInputSubsystem = "input";
constexpr std::string_view kRemoveAction = "remove";
constexpr int kHexadecimal = 16;
// The kernel's DEVPATH is the path beneath sysfs, behind a slash.
constexpr char kDevpathRoot = '/';

// A path beneath the root and the folder holding it, which has no slash left
// once it reaches `devices`.
std::string_view ParentFolder(std::string_view relative) {
  return relative.substr(0, relative.rfind('/'));
}

bool IsBeneathDevices(std::string_view relative) {
  return relative.starts_with(kDevicesFolder) &&
         relative.find('/') == kDevicesFolder.size();
}

std::string_view StripTrailingNewlines(std::string_view text) {
  while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
    text.remove_suffix(1);
  }
  return text;
}

// The last component of the target of the link at `path`, or `nullopt` for an
// entry that is no link or cannot be read.
std::optional<std::string> LinkName(const Context &context,
                                    const std::string &path) {
  const auto link = context.Files().ReadLink(path);
  if (!link) {
    return std::nullopt;
  }
  const std::optional<std::string> &target = *link;
  if (!target) {
    return std::nullopt;
  }
  return std::string(LastComponent(*target));
}

std::string At(std::string_view folder, std::string_view name) {
  return JoinPath({folder, name});
}

// Reads a capability file as a mask; a file that is missing is an empty one.
Bitmask ReadMask(const Context &context, std::string_view folder,
                 std::string_view name) {
  auto text = context.Files().ReadAttribute(At(folder, name));
  return text ? ParseBitmask(*text) : Bitmask();
}

std::uint16_t ReadBusType(const Context &context, std::string_view folder) {
  const auto text = context.Files().ReadAttribute(At(folder, "id/bustype"));
  std::uint16_t bustype = 0;
  if (text) {
    const std::string_view digits = StripTrailingNewlines(*text);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    const char *end = digits.data() + digits.size();
    std::from_chars(digits.data(), end, bustype, kHexadecimal);
  }
  return bustype;
}

// Reads the capabilities of the device at `relative` or of its nearest
// ancestor under `devices/` that has them (R21): an event device has none of
// its own.
std::optional<Capabilities> ReadCapabilities(const Context &context,
                                             std::string_view relative) {
  for (std::string_view folder = relative; IsBeneathDevices(folder);
       folder = ParentFolder(folder)) {
    if (!context.Files().Exists(At(folder, "capabilities/ev"))) {
      continue;
    }
    Capabilities caps;
    caps.ev = ReadMask(context, folder, "capabilities/ev");
    caps.key = ReadMask(context, folder, "capabilities/key");
    caps.rel = ReadMask(context, folder, "capabilities/rel");
    caps.abs = ReadMask(context, folder, "capabilities/abs");
    caps.sw = ReadMask(context, folder, "capabilities/sw");
    caps.props = ReadMask(context, folder, "properties");
    caps.bustype = ReadBusType(context, folder);
    return caps;
  }
  return std::nullopt;
}

// Fills in a device from its folder, subsystem, uevent properties and the
// action of the event it came from, empty for one read from sysfs.
Device Assemble(const Context &context, std::string_view relative,
                std::string subsystem, const Properties &uevent,
                std::string action) {
  Device device;
  device.syspath = JoinPath({context.Files().Root(), relative});
  device.sysname = std::string(LastComponent(relative));
  device.subsystem = std::move(subsystem);
  if (const auto type = FindProperty(uevent, "DEVTYPE")) {
    device.devtype = std::string(*type);
  }
  device.devnum = Devnum(uevent);
  device.devnode = Devnode(uevent, context.DevicesRoot());
  device.action = std::move(action);
  Properties input_id;
  if (device.subsystem == kInputSubsystem && device.action != kRemoveAction) {
    if (const auto caps = ReadCapabilities(context, relative)) {
      input_id = InputIdProperties(*caps);
    }
  }
  device.properties =
      DeviceProperties(uevent, kDevpathRoot + std::string(relative),
                       device.subsystem, context.DevicesRoot(), input_id);
  return device;
}

// Reads the folder at `relative`, which must hold a `uevent` file.
std::expected<Device, int> LoadFolder(const Context &context,
                                      std::string_view relative) {
  const auto uevent = context.Files().ReadAttribute(At(relative, "uevent"));
  if (!uevent) {
    const int error = uevent.error();
    return std::unexpected(error == ENOENT || error == ENOTDIR ? ENODEV
                                                               : error);
  }
  return Assemble(context, relative,
                  LinkName(context, At(relative, "subsystem")).value_or(""),
                  ParseUeventFile(*uevent), std::string());
}

// The path of `device` beneath the sysfs root.
std::string_view RelativeTo(const Context &context, const Device &device) {
  return std::string_view(device.syspath)
      .substr(context.Files().Root().size() + 1);
}

}  // namespace

std::expected<Device, int> LoadDevice(const Context &context,
                                      std::string_view path) {
  const auto relative =
      ResolveSyspath(path, context.Files().Root(), context.Files());
  if (!relative) {
    return std::unexpected(relative.error());
  }
  if (!IsBeneathDevices(*relative)) {
    return std::unexpected(ENODEV);
  }
  return LoadFolder(context, *relative);
}

std::expected<Device, int> LoadDeviceByDevnum(const Context &context, char type,
                                              std::uint64_t devnum) {
  if (type != 'c' && type != 'b') {
    return std::unexpected(EINVAL);
  }
  const MajorMinor number = SplitDevnum(devnum);
  const std::string link =
      At(type == 'c' ? "dev/char" : "dev/block",
         std::to_string(number.major) + ":" + std::to_string(number.minor));
  return LoadDevice(context, JoinPath({context.Files().Root(), link}));
}

std::expected<Device, int> LoadParent(const Context &context,
                                      const Device &device) {
  for (std::string_view folder = ParentFolder(RelativeTo(context, device));
       IsBeneathDevices(folder); folder = ParentFolder(folder)) {
    if (auto parent = LoadFolder(context, folder)) {
      return parent;
    }
  }
  return std::unexpected(ENOENT);
}

std::expected<std::string, int> ReadSysattr(const Context &context,
                                            const Device &device,
                                            std::string_view attribute) {
  const std::string path = At(RelativeTo(context, device), attribute);
  if (auto name = LinkName(context, path)) {
    return std::move(*name);
  }
  auto value = context.Files().ReadAttribute(path);
  if (!value) {
    return std::unexpected(value.error());
  }
  return std::string(StripTrailingNewlines(*value));
}

Device DeviceFromEvent(const Context &context, const Uevent &event) {
  std::string_view relative = event.devpath;
  relative.remove_prefix(relative.starts_with(kDevpathRoot) ? 1 : 0);
  return Assemble(context, relative, event.subsystem, event.properties,
                  event.action);
}

}  // namespace solibre::udev
