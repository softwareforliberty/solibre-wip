// The udev_device functions: each turns a device-layer result into a handle,
// a string or null with `errno`. Only this file counts a device's references,
// and `MakeDevice` is the one place a handle is built.
#include <cerrno>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "api/handles.h"
#include "core/match.h"
#include "core/uevent.h"
#include "device/device.h"
#include "libudev.h"

namespace solibre::udev {

udev_device *MakeDevice(::udev *context, Device device) {
  auto *handle = NewHandle<udev_device>();
  handle->context = udev_ref(context);
  handle->value = std::move(device);
  for (const Property &property : handle->value.properties) {
    handle->properties.push_back(
        {.name = property.name, .value = property.value, .next = nullptr});
  }
  LinkEntries(handle->properties);
  return handle;
}

}  // namespace solibre::udev

namespace {

// Makes the handle of a loaded device, or sets `errno` and gives null.
udev_device *Wrap(udev *context,
                  std::expected<solibre::udev::Device, int> loaded) {
  if (!loaded) {
    errno = loaded.error();
    return nullptr;
  }
  return solibre::udev::MakeDevice(context, std::move(*loaded));
}

// Drops one reference. The last frees the device, then lets go of what only
// it held: its context and its parent, whose own count may carry on.
void Release(udev_device *device) {
  while (device != nullptr && --device->refs == 0) {
    udev_device *parent = device->parent;
    udev_unref(device->context);
    solibre::udev::DeleteHandle(device);
    device = parent;
  }
}

}  // namespace

extern "C" {
// The signatures are libudev's, which take each handle as non-const.
// NOLINTBEGIN(misc-const-correctness)

struct udev_device *udev_device_new_from_syspath(struct udev *udev,
                                                 const char *syspath) {
  if (udev == nullptr || syspath == nullptr) {
    errno = EINVAL;
    return nullptr;
  }
  return Wrap(udev, solibre::udev::LoadDevice(*udev->context, syspath));
}

struct udev_device *udev_device_new_from_devnum(struct udev *udev, char type,
                                                dev_t devnum) {
  if (udev == nullptr) {
    errno = EINVAL;
    return nullptr;
  }
  return Wrap(udev,
              solibre::udev::LoadDeviceByDevnum(*udev->context, type, devnum));
}

struct udev_device *udev_device_ref(struct udev_device *udev_device) {
  if (udev_device == nullptr) {
    return nullptr;
  }
  ++udev_device->refs;
  return udev_device;
}

// Gives null whether or not it freed the device, as libudev does.
struct udev_device *udev_device_unref(struct udev_device *udev_device) {
  Release(udev_device);
  return nullptr;
}

struct udev *udev_device_get_udev(struct udev_device *udev_device) {
  return udev_device == nullptr ? nullptr : udev_device->context;
}

const char *udev_device_get_syspath(struct udev_device *udev_device) {
  return udev_device == nullptr ? nullptr : udev_device->value.syspath.c_str();
}

const char *udev_device_get_sysname(struct udev_device *udev_device) {
  return udev_device == nullptr ? nullptr : udev_device->value.sysname.c_str();
}

const char *udev_device_get_devnode(struct udev_device *udev_device) {
  if (udev_device == nullptr || !udev_device->value.devnode) {
    return nullptr;
  }
  return udev_device->value.devnode->c_str();
}

dev_t udev_device_get_devnum(struct udev_device *udev_device) {
  return udev_device == nullptr ? 0
                                : static_cast<dev_t>(udev_device->value.devnum);
}

const char *udev_device_get_action(struct udev_device *udev_device) {
  if (udev_device == nullptr || udev_device->value.action.empty()) {
    return nullptr;
  }
  return udev_device->value.action.c_str();
}

struct udev_device *udev_device_get_parent(struct udev_device *udev_device) {
  if (udev_device == nullptr) {
    errno = EINVAL;
    return nullptr;
  }
  if (!udev_device->parent_loaded) {
    udev_device->parent_loaded = true;
    auto loaded = solibre::udev::LoadParent(*udev_device->context->context,
                                            udev_device->value);
    if (loaded) {
      udev_device->parent =
          solibre::udev::MakeDevice(udev_device->context, std::move(*loaded));
    }
  }
  if (udev_device->parent == nullptr) {
    errno = ENOENT;
  }
  return udev_device->parent;
}

struct udev_device *udev_device_get_parent_with_subsystem_devtype(
    struct udev_device *udev_device, const char *subsystem,
    const char *devtype) {
  if (udev_device == nullptr || subsystem == nullptr) {
    errno = EINVAL;
    return nullptr;
  }
  std::optional<std::string_view> wanted_devtype;
  if (devtype != nullptr) {
    wanted_devtype = devtype;
  }
  for (struct udev_device *parent = udev_device_get_parent(udev_device);
       parent != nullptr; parent = udev_device_get_parent(parent)) {
    if (solibre::udev::MatchesSubsystemAndDevtype(parent->value.subsystem,
                                                  parent->value.devtype,
                                                  subsystem, wanted_devtype)) {
      return parent;
    }
  }
  return nullptr;
}

const char *udev_device_get_property_value(struct udev_device *udev_device,
                                           const char *key) {
  if (udev_device == nullptr || key == nullptr) {
    return nullptr;
  }
  for (const udev_list_entry &entry : udev_device->properties) {
    if (entry.name == key && entry.value) {
      return entry.value->c_str();
    }
  }
  return nullptr;
}

struct udev_list_entry *udev_device_get_properties_list_entry(
    struct udev_device *udev_device) {
  if (udev_device == nullptr) {
    return nullptr;
  }
  return solibre::udev::FirstEntry(udev_device->properties);
}

const char *udev_device_get_sysattr_value(struct udev_device *udev_device,
                                          const char *sysattr) {
  if (udev_device == nullptr || sysattr == nullptr) {
    errno = EINVAL;
    return nullptr;
  }
  if (const auto cached = udev_device->sysattrs.find(sysattr);
      cached != udev_device->sysattrs.end()) {
    return cached->second.c_str();
  }
  auto value = solibre::udev::ReadSysattr(*udev_device->context->context,
                                          udev_device->value, sysattr);
  if (!value) {
    errno = value.error();
    return nullptr;
  }
  return udev_device->sysattrs.emplace(sysattr, std::move(*value))
      .first->second.c_str();
}

int udev_device_get_is_initialized(struct udev_device *udev_device) {
  return udev_device == nullptr ? 0 : 1;
}

// NOLINTEND(misc-const-correctness)
}  // extern "C"
