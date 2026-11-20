// The device helper's service: one `DeviceSession` per connection, over the
// generated `devices` codec (R3, R27).
#ifndef SOLIBRE_DISPLAY_DEVICE_HELPER_SYS_SERVICE_H_
#define SOLIBRE_DISPLAY_DEVICE_HELPER_SYS_SERVICE_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/connection.h"
#include "core/device_session.h"
#include "helper-common/sys/serve.h"
#include "shared/transport.h"

namespace solibre::display {

class DeviceService final : public Service {
 public:
  DeviceService(DeviceOps &devices, std::string_view devices_folder);

  Reaction Hello() override;
  Reaction Receive(Incoming &&incoming) override;
  Reaction Stopping() override;
  std::vector<std::string> Ended() override;

 private:
  DeviceOps *devices_;
  std::string devices_folder_;
  std::optional<DeviceSession> session_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DEVICE_HELPER_SYS_SERVICE_H_
