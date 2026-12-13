// What the tests of the device layer share: a context over a fake tree and a
// device's property by name.
#ifndef SOLIBRE_UDEV_TESTS_DEVICE_SUPPORT_H_
#define SOLIBRE_UDEV_TESTS_DEVICE_SUPPORT_H_

#include <string>
#include <string_view>
#include <utility>

#include "../../../../tests/support/check.h"
#include "core/uevent.h"
#include "device/context.h"
#include "device/device.h"
#include "fake_tree.h"

namespace solibre::udev {

/// A context over the tree with "/dev" for the devices' root.
inline Context OpenContext(const Tree &tree) {
  auto context = Context::Open(tree.Root(), "/dev");
  CHECK(context.has_value());
  return std::move(*context);
}

/// The value of a property, or "-" when the device has none.
inline std::string Value(const Device &device, std::string_view name) {
  const auto value = FindProperty(device.properties, name);
  return value.has_value() ? std::string(*value) : "-";
}

}  // namespace solibre::udev

#endif  // SOLIBRE_UDEV_TESTS_DEVICE_SUPPORT_H_
