// A libFuzzer harness over the service's decoder (config-service R45, Q2): any
// bytes give a message or a rejection with a reason, without a crash, a hang or
// a sanitizer report, and a message it takes encodes to bytes that decode to
// the same bytes again.
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>

#include "core/protocol.h"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data,
                                      std::size_t size) {
  using solibre::config::DecodeClient;
  using solibre::config::Encode;
  const auto message = DecodeClient(std::as_bytes(std::span(data, size)));
  if (!message) {
    if (message.error().reason.empty()) {
      std::abort();
    }
    return 0;
  }
  const auto bytes = Encode(*message);
  const auto again = DecodeClient(bytes);
  if (!again || Encode(*again) != bytes) {
    std::abort();
  }
  return 0;
}
