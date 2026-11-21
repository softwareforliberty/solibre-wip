#include "helper-common/core/lines.h"

#include <string>
#include <string_view>

namespace solibre::display {

std::string HelperLines::Prefixed(std::string_view text) const {
  return std::string(program) + ": " + std::string(text);
}

std::string HelperLines::Failure(std::string_view what,
                                 std::string_view reason) const {
  return Prefixed(std::string(what) + ": " + std::string(reason));
}

std::string HelperLines::IsAFolder(std::string_view path) const {
  return Prefixed(std::string(path) + " is a folder");
}

std::string HelperLines::CannotCreate(std::string_view path,
                                      std::string_view reason) const {
  return Prefixed("cannot create " + std::string(path) + ": " +
                  std::string(reason));
}

}  // namespace solibre::display
