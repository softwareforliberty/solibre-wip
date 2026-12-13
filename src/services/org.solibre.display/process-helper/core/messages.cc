#include "core/messages.h"

#include <string>
#include <string_view>

namespace solibre::display {

std::string NotReadyMessage(std::string_view path) {
  return kLines.Prefixed(std::string(path) + " is not ready");
}

std::string ProcessesRemainMessage() {
  return kLines.Prefixed("display processes remain after 5 seconds");
}

}  // namespace solibre::display
