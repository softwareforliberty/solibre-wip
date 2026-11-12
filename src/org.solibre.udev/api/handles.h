// The opaque handles of libudev's C interface. A handle holds its C++ value,
// a reference count and the references it keeps; the functions in this
// folder's other files are the only code that counts or releases them (R27).
#ifndef SOLIBRE_UDEV_API_HANDLES_H_
#define SOLIBRE_UDEV_API_HANDLES_H_

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/match.h"
#include "core/ports.h"
#include "device/context.h"
#include "device/device.h"
#include "device/monitor.h"
#include "libudev.h"

// The handle names are the C interface's.
// NOLINTBEGIN(readability-identifier-naming)

/// A context: the roots every object of it reads.
struct udev {
  int refs = 1;
  std::unique_ptr<solibre::udev::Context> context;
};

/// One entry of a list: a syspath, or a property.
struct udev_list_entry {
  std::string name;
  std::optional<std::string> value;
  udev_list_entry *next = nullptr;
};

/// A device. It keeps a reference on its context and owns its parent.
struct udev_device {
  int refs = 1;
  udev *context = nullptr;
  solibre::udev::Device value;
  udev_device *parent = nullptr;
  bool parent_loaded = false;
  std::vector<udev_list_entry> properties;
  /// Values read so far, so the pointers given out stay valid.
  std::map<std::string, std::string, std::less<>> sysattrs;
};

/// An enumeration: its matches and the entries of its last scan. It cannot
/// be referenced more than once.
struct udev_enumerate {
  udev *context = nullptr;
  solibre::udev::DeviceFilter filter;
  std::vector<udev_list_entry> entries;
};

/// A monitor of kernel events. It cannot be referenced more than once.
struct udev_monitor {
  udev *context = nullptr;
  std::unique_ptr<solibre::udev::Monitor> monitor;
};

// NOLINTEND(readability-identifier-naming)

namespace solibre::udev {

/// Makes a handle. The C interface gives handles to its callers as raw
/// pointers, so this and `DeleteHandle` are the one place a handle is
/// created with `new` and destroyed with `delete`.
template <typename Handle>
[[nodiscard]] Handle *NewHandle() {
  return new Handle();  // NOLINT(cppcoreguidelines-owning-memory)
}

/// Destroys a handle made by `NewHandle`.
template <typename Handle>
void DeleteHandle(Handle *handle) {
  delete handle;  // NOLINT(cppcoreguidelines-owning-memory)
}

/// Makes a context whose sysfs root is at `sysfs` and whose device root is
/// `devices`, or gives null with `errno` set. `udev_new` makes it with the
/// hierarchy's paths; the tests give fake roots.
[[nodiscard]] ::udev *MakeContext(std::string_view sysfs,
                                  std::string_view devices);

/// Makes a monitor over `source`, which keeps a reference on `context`;
/// `udev_monitor_new_from_netlink` gives it the kernel's socket, the tests a
/// scripted source.
[[nodiscard]] udev_monitor *MakeMonitor(::udev *context,
                                        std::unique_ptr<UeventSource> source);

/// Makes a device handle over `device`, which keeps a reference on `context`.
[[nodiscard]] udev_device *MakeDevice(::udev *context, Device device);

/// Links the entries of a list, so that each one's `next` is the one after
/// it. The entries must not move afterwards.
void LinkEntries(std::vector<udev_list_entry> &entries);

/// Gives the first entry of a list, or null for an empty one.
[[nodiscard]] udev_list_entry *FirstEntry(
    std::vector<udev_list_entry> &entries);

}  // namespace solibre::udev

#endif  // SOLIBRE_UDEV_API_HANDLES_H_
