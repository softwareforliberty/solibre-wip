// A libFuzzer harness over the KDL parser (R55, Q2): any bytes give a
// document or an error that prints, without a crash, a hang or a sanitizer
// report.
#include <kdl.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data,
                                      std::size_t size) {
  const std::span<const std::uint8_t> input(data, size);
  const std::string text(input.begin(), input.end());
  const auto document = solibre::kdl::Parse(text);
  if (!document && document.error().Message().empty()) {
    std::abort();
  }
  return 0;
}
