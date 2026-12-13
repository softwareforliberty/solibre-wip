#include "core/messages.h"

#include <string>
#include <string_view>

namespace solibre::display {

std::string NotAFolderMessage(std::string_view path) {
  return kLines.Prefixed(std::string(path) + " is not a folder");
}

std::string CannotTakeBackMessage(std::string_view path,
                                  std::string_view reason) {
  return kLines.Prefixed("cannot take back " + std::string(path) + ": " +
                         std::string(reason));
}

std::string MadeAfterStartMessage(std::string_view path) {
  return kLines.Prefixed(std::string(path) + " was made after its start");
}

}  // namespace solibre::display
