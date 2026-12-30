#include "breadcrumb_elision.h"

#include <cstddef>
#include <vector>

namespace solibre::toolkit::detail {

std::vector<BreadcrumbPart> BreadcrumbElision(std::size_t count,
                                              std::size_t most_shown) {
  std::vector<BreadcrumbPart> parts;
  if (count <= most_shown) {
    for (std::size_t index = 0; index < count; ++index) {
      parts.push_back({.ellipsis = false, .index = index});
    }
    return parts;
  }
  parts.push_back({.ellipsis = false, .index = 0});
  parts.push_back({.ellipsis = true, .index = 0});
  for (std::size_t index = count - (most_shown - 1); index < count; ++index) {
    parts.push_back({.ellipsis = false, .index = index});
  }
  return parts;
}

}  // namespace solibre::toolkit::detail
