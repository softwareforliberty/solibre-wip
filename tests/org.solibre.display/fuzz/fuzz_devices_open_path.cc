// A libFuzzer harness over the device helper's check of an `open` request's
// path (scene-workers Q2, R15): a request that the devices interface's decoder
// accepts never makes the resolver read a link outside the devices folder (or
// above it), and the path it gives is the folder or a place in it, whatever the
// links in between say. The links are built from the input: a name that starts
// with `l` is a link to the rest of the name, with `_` for `/`, so a path can
// climb with `..`.
#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "device-helper/core/policy.h"
#include "fuzz_codec.h"
#include "protocol/devices.h"
#include "shared/transport.h"

namespace {

constexpr std::string_view kDevices = "/virtual/devices";

// A tree whose reads are checked: a read outside the folder or above it ends
// the run.
class CheckedLinks : public solibre::display::LinkReader {
 public:
  [[nodiscard]] std::expected<std::optional<std::string>, int> ReadLink(
      std::string_view path) const override {
    const bool in = path == kDevices || path.starts_with("/virtual/devices/");
    if (!in && path != "/" && path != "/virtual") {
      std::abort();
    }
    const std::string_view name = path.substr(path.rfind('/') + 1);
    if (!name.starts_with('l')) {
      return std::nullopt;
    }
    std::string target(name.substr(1));
    std::ranges::replace(target, '_', '/');
    return target;
  }
};

// The decoder's message, after the path of an `open` has been resolved.
std::expected<solibre::display::protocol::devices::FromCore,
              solibre::display::DecodeError>
DecodeAndResolve(solibre::display::Incoming &&incoming) {
  namespace devices = solibre::display::protocol::devices;
  auto decoded = devices::DecodeFromCore(std::move(incoming));
  if (!decoded) {
    return decoded;
  }
  if (const auto *open = std::get_if<devices::Open>(&*decoded)) {
    const auto resolved = solibre::display::ResolveDevicePath(
        open->path, kDevices, CheckedLinks());
    if (resolved && *resolved != kDevices &&
        !resolved->starts_with("/virtual/devices/")) {
      std::abort();
    }
  }
  return decoded;
}

}  // namespace

SOLIBRE_FUZZ_DECODER(DecodeAndResolve)
