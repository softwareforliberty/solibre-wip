// A monitor over an event source: the filters and the devices received.
#include "device/monitor.h"

#include <expected>
#include <optional>
#include "core/ports.h"
#include "core/uevent.h"
#include "device/context.h"
#include "device/device.h"

namespace solibre::udev {

std::expected<std::optional<Device>, int> Monitor::Receive(
    const Context &context) {
  while (true) {
    const auto datagram = source_->Receive();
    if (!datagram) {
      return std::unexpected(datagram.error());
    }
    const std::optional<Datagram> &pending = *datagram;
    if (!pending) {
      return std::nullopt;
    }
    const std::optional<Uevent> event = AcceptUevent(*pending);
    if (!event) {
      continue;
    }
    const auto devtype = FindProperty(event->properties, "DEVTYPE");
    if (filter_.Matches(event->subsystem, devtype.value_or(""))) {
      return DeviceFromEvent(context, *event);
    }
  }
}

}  // namespace solibre::udev
