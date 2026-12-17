#include "display_text.h"

#include <string_view>

#include "scene/menus.h"

namespace solibre::toolkit::detail {

bool IsDisplayText(std::string_view text) {
  return display::scene::IsDisplayText(text);
}

}  // namespace solibre::toolkit::detail
