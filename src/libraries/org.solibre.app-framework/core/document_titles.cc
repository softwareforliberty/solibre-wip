#include "document_titles.h"

#include <algorithm>
#include <span>
#include <string>
#include <string_view>

#include "display_name.h"

namespace solibre::appframework::detail {

namespace {

constexpr std::string_view kUntitled = "Untitled";
constexpr std::string_view kEdited = " \xE2\x80\x94 Edited";

// The last segment of a path: what follows the last `/`.
std::string_view LastSegment(std::string_view path) {
  return path.substr(path.rfind('/') + 1);
}

}  // namespace

std::string NameOf(std::string_view path, int untitled) {
  if (!path.empty()) {
    return DisplayName(LastSegment(path));
  }
  std::string name(kUntitled);
  if (untitled > 1) {
    name += ' ';
    name += std::to_string(untitled);
  }
  return name;
}

std::string TitleOf(std::string_view path, int untitled, bool edited) {
  std::string title = NameOf(path, untitled);
  if (edited) {
    title += kEdited;
  }
  return title;
}

int LowestFreeUntitled(std::span<const int> taken) {
  int lowest = 1;
  while (std::ranges::find(taken, lowest) != taken.end()) {
    ++lowest;
  }
  return lowest;
}

}  // namespace solibre::appframework::detail
