#include "text_bytes.h"

#include <span>
#include <string_view>

#include "scene/text_check.h"

namespace solibre::appframework::detail {

bool BytesAreText(std::span<const char> bytes) {
  // The scene's check refuses a NUL as well as bad UTF-8.
  return display::scene::IsText(std::string_view(bytes.data(), bytes.size()));
}

}  // namespace solibre::appframework::detail
