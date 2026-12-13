#include "area_text_body.h"

#include <cstddef>
#include <expected>
#include <functional>
#include <string>
#include <string_view>

#include <solibre/toolkit/error.h>

namespace solibre::toolkit::detail {

void AreaTextBody::ForEachChunk(
    const std::function<void(std::string_view)> &visit) const {
  rope_.ForEachChunk(0, rope_.Size(), visit);
}

std::expected<std::string, Error> AreaTextBody::Copy(std::size_t begin,
                                                     std::size_t end,
                                                     std::size_t limit) const {
  if (begin > end || end > rope_.Size()) {
    return std::unexpected(Error::kOutOfRange);
  }
  if (end - begin > limit) {
    return std::unexpected(Error::kNoMemory);
  }
  std::string bytes;
  bytes.reserve(end - begin);
  rope_.ForEachChunk(begin, end,
                     [&bytes](std::string_view chunk) { bytes.append(chunk); });
  return bytes;
}

}  // namespace solibre::toolkit::detail
