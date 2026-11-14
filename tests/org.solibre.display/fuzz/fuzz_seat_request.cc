// A libFuzzer harness over the seat helper's request decoder and path check
// (R4, R54, Q2): any bytes give a request or a rejection, a request that
// decodes encodes back to a message that decodes to the same request, and the
// path of an `open` never makes the resolver read a link outside the devices
// folder (or above it), whatever the links in between say.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>

#include "seat-helper/core/policy.h"
#include "shared/protocol.h"

namespace {

constexpr std::string_view kDevices = "/virtual/devices";

using solibre::display::CloseRequest;
using solibre::display::DecodeRequest;
using solibre::display::EncodeClose;
using solibre::display::EncodeOpen;
using solibre::display::OpenRequest;
using solibre::display::Request;

bool OpenRoundTrips(const OpenRequest &open) {
  const auto encoded = EncodeOpen(open.flags, open.path);
  if (!encoded) {
    return false;
  }
  const std::optional<Request> again = DecodeRequest(*encoded, {});
  const auto *same = again ? std::get_if<OpenRequest>(&*again) : nullptr;
  return same != nullptr && same->flags == open.flags &&
         same->path == open.path;
}

// A tree whose reads are checked: a read outside the folder or above it ends
// the run. A name that starts with `l` is a link to the rest of the name, with
// `_` for `/`, so the input itself builds links that climb with `..`.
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

bool CloseRoundTrips(const CloseRequest &close) {
  const std::optional<Request> again =
      DecodeRequest(EncodeClose(close.handle), {});
  const auto *same = again ? std::get_if<CloseRequest>(&*again) : nullptr;
  return same != nullptr && same->handle == close.handle;
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data,
                                      std::size_t size) {
  const solibre::display::Received received{
      .truncated = size > solibre::display::kMaxRequestSize,
      .control_data = false};
  const std::span<const std::uint8_t> input(data, size);
  const auto bytes = std::as_bytes(
      input.first(std::min(size, solibre::display::kMaxRequestSize)));
  const std::optional<Request> request = DecodeRequest(bytes, received);
  if (!request) {
    return 0;
  }
  if (const auto *open = std::get_if<OpenRequest>(&*request)) {
    // CheckedLinks ends the run on a read outside the folder, and a path it
    // gives must be the folder or a place in it.
    const auto resolved = solibre::display::ResolveDevicePath(
        open->path, kDevices, CheckedLinks());
    if (resolved && *resolved != kDevices &&
        !resolved->starts_with("/virtual/devices/")) {
      std::abort();
    }
  }
  const bool round_trips =
      std::holds_alternative<OpenRequest>(*request)
          ? OpenRoundTrips(std::get<OpenRequest>(*request))
          : CloseRoundTrips(std::get<CloseRequest>(*request));
  if (!round_trips) {
    std::abort();
  }
  return 0;
}
