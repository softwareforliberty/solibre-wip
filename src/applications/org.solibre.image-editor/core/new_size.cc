#include "core/new_size.h"

#include "core/canvas.h"

namespace solibre::imageeditor {

std::optional<int> ParseSide(std::string_view text) {
  if (text.empty() || text.size() > 4 || text.front() == '0') {
    return std::nullopt;
  }
  int value = 0;
  for (const char c : text) {
    if (c < '0' || c > '9') {
      return std::nullopt;
    }
    value = value * 10 + (c - '0');
  }
  if (value < 1 || value > kMaxSide) {
    return std::nullopt;
  }
  return value;
}

}  // namespace solibre::imageeditor
