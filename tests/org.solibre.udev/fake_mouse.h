// The sysfs devices of a PS/2 mouse in a fake tree, for the tests that read
// devices (R20, R21).
#ifndef SOLIBRE_UDEV_TESTS_FAKE_MOUSE_H_
#define SOLIBRE_UDEV_TESTS_FAKE_MOUSE_H_

#include <string>
#include <string_view>

#include "fake_tree.h"
#include "scripted_source.h"

namespace solibre::udev {

/// The mouse's input device, beneath the tree's root.
inline constexpr std::string_view kMouse = "devices/virtual/input/input1";
/// Its event device, a child of the input device.
inline constexpr std::string_view kMouseNode =
    "devices/virtual/input/input1/event1";

/// Adds the mouse: an input device with its capabilities and its event
/// device, which has none of its own, and the links to the event device
/// (`dev/char/13:65` and `class/input/event1`). `bustype` is the content of
/// `id/bustype`.
inline void AddMouse(const Tree &tree, std::string_view bustype = "0011") {
  const std::string input(kMouse);
  tree.File(input + "/uevent", "PRODUCT=11/2/6/0\nNAME=\"Mouse\"\n");
  tree.Link(input + "/subsystem", "../../../../class/input");
  tree.File(input + "/id/bustype", std::string(bustype) + "\n");
  tree.File(input + "/capabilities/ev", "7\n");
  tree.File(input + "/capabilities/key",
            "1f0000 0000000000000000 0000000000000000 0000000000000000 "
            "0000000000000000\n");
  tree.File(input + "/capabilities/rel", "143\n");
  tree.File(input + "/capabilities/abs", "0\n");
  tree.File(input + "/capabilities/sw", "0\n");
  tree.File(input + "/properties", "0\n");
  const std::string node(kMouseNode);
  tree.File(node + "/uevent", "MAJOR=13\nMINOR=65\nDEVNAME=input/event1\n");
  tree.Link(node + "/subsystem", "../../../../../class/input");
  tree.Link("dev/char/13:65", "../../" + node);
  tree.Link("class/input/event1", "../../" + node);
}

/// Adds the mouse with a `product_serial` nobody can read and a `name` anyone
/// can (R25).
inline void AddMouseWithUnreadableSerial(const Tree &tree) {
  AddMouse(tree);
  const std::string input(kMouse);
  tree.File(input + "/product_serial", "secret\n");
  tree.MakeUnreadable(input + "/product_serial");
  tree.File(input + "/name", "Mouse\n");
}

/// A kernel event of the given action on the mouse's event device.
inline Scripted MouseEvent(std::string_view action) {
  const std::string action_pair = "ACTION=" + std::string(action);
  return Kernel({action_pair, "DEVPATH=/devices/virtual/input/input1/event1",
                 "SUBSYSTEM=input", "MAJOR=13", "MINOR=65",
                 "DEVNAME=input/event1"});
}

}  // namespace solibre::udev

#endif  // SOLIBRE_UDEV_TESTS_FAKE_MOUSE_H_
