#include "save_start.h"

#include <cstddef>
#include <string>
#include <string_view>

#include "document_save_name.h"

namespace solibre::appframework::detail {

namespace {

constexpr char kSeparator = '/';

}  // namespace

SaveStart SaveStartOf(std::string_view last_path, std::string_view untitled) {
  const std::size_t last = last_path.rfind(kSeparator);
  SaveStart start;
  start.name = SuggestedName(last_path, untitled);
  if (last == std::string_view::npos) {
    return start;
  }
  // The root's own name is the separator alone.
  start.folder = std::string(last_path.substr(0, last == 0 ? 1 : last));
  return start;
}

}  // namespace solibre::appframework::detail
