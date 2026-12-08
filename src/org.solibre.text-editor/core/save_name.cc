#include "save_name.h"

#include <cstddef>
#include <string>
#include <string_view>

#include "browse/core/listing.h"

namespace solibre::texteditor {

namespace {

constexpr std::string_view kDefault = "Untitled.txt";
constexpr std::size_t kLongestName = 255;

}  // namespace

std::string SuggestedName(std::string_view path) {
  const std::string_view name = path.substr(path.rfind('/') + 1);
  // Printable changes each byte that isn't valid UTF-8, so it is the name's
  // own only when the name is valid.
  if (path.empty() || files::Printable(name) != name) {
    return std::string(kDefault);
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

}  // namespace solibre::texteditor
