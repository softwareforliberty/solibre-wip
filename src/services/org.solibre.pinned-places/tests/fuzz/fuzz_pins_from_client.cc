// A libFuzzer harness over the service's decoder of what a client sends
// (pinned-folders Q2, R15, R18): any bytes give a message or a rejection with
// a reason, without a crash, a hang or a sanitizer report, and a message it
// takes encodes to bytes that decode to the same message again.
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <variant>

#include "core/pin_list.h"
#include "core/wire.h"

namespace {

using solibre::pinned_places::ClientEvent;
using solibre::pinned_places::DecodeClient;
using solibre::pinned_places::EncodeHello;
using solibre::pinned_places::EncodeRequest;
using solibre::pinned_places::Hello;
using solibre::pinned_places::Packet;
using solibre::pinned_places::Request;

Packet Encoded(const ClientEvent &event) {
  if (const Hello *hello = std::get_if<Hello>(&event)) {
    return EncodeHello(*hello);
  }
  return EncodeRequest(std::get<Request>(event));
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data,
                                      std::size_t size) {
  const auto event = DecodeClient(std::as_bytes(std::span(data, size)), false);
  if (!event) {
    if (event.error().problem.empty()) {
      std::abort();
    }
    return 0;
  }
  const Packet bytes = Encoded(*event);
  const auto again = DecodeClient(bytes, false);
  if (bytes.empty() || !again || Encoded(*again) != bytes) {
    std::abort();
  }
  return 0;
}
