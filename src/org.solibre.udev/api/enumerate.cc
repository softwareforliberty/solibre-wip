// The udev_enumerate functions: the matches are kept on the handle, and a scan
// replaces its list of entries.
#include <cerrno>
#include <expected>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "api/handles.h"
#include "device/scan.h"
#include "libudev.h"

extern "C" {

struct udev_enumerate *udev_enumerate_new(struct udev *udev) {
  if (udev == nullptr) {
    errno = EINVAL;
    return nullptr;
  }
  auto *handle = solibre::udev::NewHandle<udev_enumerate>();
  handle->context = udev_ref(udev);
  return handle;
}

// Gives null whether or not it freed the enumeration; none can be referenced
// more than once.
struct udev_enumerate *udev_enumerate_unref(
    struct udev_enumerate *udev_enumerate) {
  if (udev_enumerate == nullptr) {
    return nullptr;
  }
  udev_unref(udev_enumerate->context);
  solibre::udev::DeleteHandle(udev_enumerate);
  return nullptr;
}

int udev_enumerate_add_match_subsystem(struct udev_enumerate *udev_enumerate,
                                       const char *subsystem) {
  if (udev_enumerate == nullptr || subsystem == nullptr) {
    return -EINVAL;
  }
  udev_enumerate->filter.AddSubsystem(subsystem);
  return 0;
}

int udev_enumerate_add_match_sysname(struct udev_enumerate *udev_enumerate,
                                     const char *sysname) {
  if (udev_enumerate == nullptr || sysname == nullptr) {
    return -EINVAL;
  }
  udev_enumerate->filter.AddSysname(sysname);
  return 0;
}

int udev_enumerate_scan_devices(struct udev_enumerate *udev_enumerate) {
  if (udev_enumerate == nullptr) {
    return -EINVAL;
  }
  auto found = solibre::udev::ScanDevices(*udev_enumerate->context->context,
                                          udev_enumerate->filter);
  if (!found) {
    return -found.error();
  }
  udev_enumerate->entries.clear();
  for (std::string &syspath : *found) {
    udev_enumerate->entries.push_back(
        {.name = std::move(syspath), .value = std::nullopt, .next = nullptr});
  }
  solibre::udev::LinkEntries(udev_enumerate->entries);
  return 0;
}

struct udev_list_entry *udev_enumerate_get_list_entry(
    struct udev_enumerate *udev_enumerate) {
  if (udev_enumerate == nullptr) {
    return nullptr;
  }
  return solibre::udev::FirstEntry(udev_enumerate->entries);
}

}  // extern "C"
