// A libFuzzer harness over the seat helper's request decoder (R54, Q2): any
// bytes give a request or a rejection, and a request that decodes encodes
// back to a message that decodes to the same request.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <span>
#include <variant>

#include "shared/protocol.h"

namespace {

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
  const bool round_trips =
      std::holds_alternative<OpenRequest>(*request)
          ? OpenRoundTrips(std::get<OpenRequest>(*request))
          : CloseRoundTrips(std::get<CloseRequest>(*request));
  if (!round_trips) {
    std::abort();
  }
  return 0;
}
