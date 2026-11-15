// A libFuzzer harness over the app interface's decoder of what the
// worker side sends (scene-workers Q2).
#include <cstddef>
#include <cstdint>

#include "fuzz_codec.h"
#include "protocol/app.h"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data,
                                      std::size_t size) {
  solibre::display::FuzzDecoder(
      data, size, solibre::display::protocol::app::DecodeFromWorker);
  return 0;
}
