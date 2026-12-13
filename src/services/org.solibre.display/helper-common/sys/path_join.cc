#include "helper-common/sys/path_join.h"

#include <initializer_list>
#include <string>
#include <string_view>

namespace solibre::display {

std::string JoinPath(std::initializer_list<std::string_view> parts) {
  constexpr char kSeparator = '/';
  std::string path;
  for (std::string_view part : parts) {
    if (part.empty()) {
      continue;
    }
    if (!path.empty() && path.back() == kSeparator) {
      while (part.starts_with(kSeparator)) {
        part.remove_prefix(1);
      }
    } else if (!path.empty() && !part.starts_with(kSeparator)) {
      path += kSeparator;
    }
    path += part;
  }
  return path;
}

std::string_view RelativeToRoot(std::string_view path) {
  while (path.starts_with('/')) {
    path.remove_prefix(1);
  }
  return path;
}

}  // namespace solibre::display
