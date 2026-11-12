// udev_new, udev_ref and udev_unref, and the internal constructor of a
// context that the tests use to give it fake roots.
#include <cerrno>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/paths.h>

#include "api/handles.h"
#include "device/context.h"
#include "libudev.h"

namespace solibre::udev {

::udev *MakeContext(std::string_view sysfs, std::string_view devices) {
  auto context = Context::Open(sysfs, std::string(devices));
  if (!context) {
    errno = context.error();
    return nullptr;
  }
  auto *handle = NewHandle<::udev>();
  handle->context = std::make_unique<Context>(std::move(*context));
  return handle;
}

}  // namespace solibre::udev

extern "C" {

struct udev *udev_new(void) {
  return solibre::udev::MakeContext(SOLIBRE_PATH_VIRTUAL_KERNEL,
                                    SOLIBRE_PATH_VIRTUAL_DEVICES);
}

struct udev *udev_ref(struct udev *udev) {
  if (udev == nullptr) {
    return nullptr;
  }
  ++udev->refs;
  return udev;
}

// Gives null when it freed the context, the context while it is referenced.
struct udev *udev_unref(struct udev *udev) {
  if (udev == nullptr) {
    return nullptr;
  }
  if (--udev->refs > 0) {
    return udev;
  }
  solibre::udev::DeleteHandle(udev);
  return nullptr;
}

}  // extern "C"
