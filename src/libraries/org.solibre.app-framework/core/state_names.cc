#include "state_names.h"

#include <algorithm>
#include <string_view>

namespace solibre::appframework::detail {

namespace {

bool IsEditionCharacter(char each) {
  return (each >= 'a' && each <= 'z') || (each >= '0' && each <= '9') ||
         each == '-';
}

}  // namespace

bool IsEditionId(std::string_view edition) {
  return !edition.empty() && edition.size() <= kMostEditionIdBytes &&
         std::ranges::all_of(edition, IsEditionCharacter);
}

bool IsAppId(std::string_view id) {
  return !id.empty() && !id.contains('/') && !id.starts_with('.');
}

}  // namespace solibre::appframework::detail
