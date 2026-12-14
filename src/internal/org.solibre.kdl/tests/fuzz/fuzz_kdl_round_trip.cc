// A libFuzzer harness over the KDL writer (config-service R58, Q2): any bytes
// that parse must write, and R58's two equalities must hold: the text parses
// to an equal document, and writing that again gives the same text.
#include <kdl.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <string>

#include "../equal.h"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data,
                                      std::size_t size) {
  using solibre::kdl::testing::Equal;
  const std::span<const std::uint8_t> input(data, size);
  const auto parsed =
      solibre::kdl::Parse(std::string(input.begin(), input.end()));
  if (!parsed) {
    return 0;
  }
  const auto written = solibre::kdl::Write(*parsed);
  if (!written) {
    std::abort();
  }
  const auto reparsed = solibre::kdl::Parse(*written);
  if (!reparsed || !Equal(*parsed, *reparsed)) {
    std::abort();
  }
  const auto again = solibre::kdl::Write(*reparsed);
  if (!again || *again != *written) {
    std::abort();
  }
  return 0;
}
