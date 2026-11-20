#include "sys/service.h"

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/connection.h"
#include "core/device_session.h"
#include "helper-common/sys/carry.h"
#include "helper-common/sys/files.h"
#include "helper-common/sys/serve.h"
#include "protocol/devices.h"
#include "shared/transport.h"

namespace solibre::display {

namespace {

// The devices interface's generated encoder, for `CarryStep`.
struct DevicesCodec {
  template <typename Message>
  static auto Encode(const Message &message) {
    return protocol::devices::Encode(message);
  }
};

}  // namespace

DeviceService::DeviceService(DeviceOps &devices,
                             std::string_view devices_folder)
    : devices_(&devices), devices_folder_(devices_folder) {}

Reaction DeviceService::Hello() {
  session_.emplace(*devices_, devices_folder_, ErrorText);
  return CarryStep<DevicesCodec>(DeviceSession::Begin());
}

Reaction DeviceService::Receive(Incoming &&incoming) {
  auto message = protocol::devices::DecodeFromCore(std::move(incoming));
  if (!message || !session_) {
    return Reaction{{}, true, false, {}};
  }
  return CarryStep<DevicesCodec>(session_->Receive(*std::move(message)));
}

Reaction DeviceService::Stopping() {
  return CarryStep<DevicesCodec>(DeviceSession::Stopping());
}

std::vector<std::string> DeviceService::Ended() {
  if (!session_) {
    return {};
  }
  auto lines = session_->Finish().lines;
  session_.reset();
  return lines;
}

}  // namespace solibre::display
