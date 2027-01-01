#include "display_text.h"

#include <cstddef>
#include <string_view>

#include "scene/menus.h"

namespace solibre::toolkit::detail {

bool IsDisplayText(std::string_view text) {
  return display::scene::IsDisplayText(text);
}

bool IsTitle(std::string_view text, std::size_t most_bytes) {
  return !text.empty() && text.size() <= most_bytes && IsDisplayText(text);
}

}  // namespace solibre::toolkit::detail
