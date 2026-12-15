#include "document_save_name.h"

#include <cstddef>
#include <string>
#include <string_view>

#include "display_name.h"
// jscpd:ignore-start (a copy of Text Editor's code, until the shared-file-parts
// adoption run makes Text Editor use this one)

namespace solibre::toolkit::detail {

namespace {

constexpr std::size_t kLongestName = 255;

}  // namespace

std::string SuggestedName(std::string_view path, std::string_view untitled) {
  const std::string_view name = path.substr(path.rfind('/') + 1);
  // Printable changes each byte that isn't valid UTF-8, so it is the name's
  // own only when the name is valid.
  if (path.empty() || Printable(name) != name) {
    return std::string(untitled);
  }
  return std::string(name);
}

std::string JoinedPath(const std::string &folder, const std::string &name) {
  return folder.ends_with('/') ? folder + name : folder + '/' + name;
}

bool SaveEnabled(std::string_view name) {
  return !name.empty() && name.size() <= kLongestName && name != "." &&
         name != ".." && !name.starts_with('.') &&
         name.find('/') == std::string_view::npos;
}

}  // namespace solibre::toolkit::detail
// jscpd:ignore-end
