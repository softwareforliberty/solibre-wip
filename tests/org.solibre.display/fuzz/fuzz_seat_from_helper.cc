// A libFuzzer harness over the seat interface's decoder of what the
// helper side sends (scene-workers Q2).
#include <cstddef>
#include <cstdint>

#include "fuzz_codec.h"
#include "protocol/seat.h"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data,
                                      std::size_t size) {
  solibre::display::FuzzDecoder(
      data, size, solibre::display::protocol::seat::DecodeFromHelper);
  return 0;
}
