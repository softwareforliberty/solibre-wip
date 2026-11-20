#include "helper-common/core/lines.h"

#include <string>
#include <string_view>

namespace solibre::display {

std::string HelperLines::Prefixed(std::string_view text) const {
  std::string line(program);
  line += ": ";
  line += text;
  return line;
}

std::string HelperLines::Failure(std::string_view what,
                                 std::string_view reason) const {
  std::string text(what);
  text += ": ";
  text += reason;
  return Prefixed(text);
}

std::string HelperLines::IsAFolder(std::string_view path) const {
  std::string text(path);
  text += " is a folder";
  return Prefixed(text);
}

std::string HelperLines::CannotCreate(std::string_view path,
                                      std::string_view reason) const {
  std::string text = "cannot create ";
  text += path;
  text += ": ";
  text += reason;
  return Prefixed(text);
}

}  // namespace solibre::display
