#include <solibre/toolkit/text_cut.h>

#include <cstddef>
#include <string_view>

#include "core/text_cut.h"

namespace solibre::toolkit {

std::string_view CutAtCharacter(std::string_view text, std::size_t limit) {
  return detail::CutAt(text, limit);
}

}  // namespace solibre::toolkit
