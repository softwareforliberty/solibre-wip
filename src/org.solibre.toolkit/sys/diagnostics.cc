#include "diagnostics.h"

#include <unistd.h>

#include <string>
#include <string_view>

namespace solibre::toolkit::detail {
namespace {

constexpr int kStandardError = 2;

}  // namespace

void Report(std::string_view what) {
  std::string line = "toolkit: ";
  line += what;
  line.push_back('\n');
  static_cast<void>(::write(kStandardError, line.c_str(), line.size()));
}

}  // namespace solibre::toolkit::detail
