// The process helper's lines (R8, R13).
#ifndef SOLIBRE_DISPLAY_PROCESS_HELPER_CORE_MESSAGES_H_
#define SOLIBRE_DISPLAY_PROCESS_HELPER_CORE_MESSAGES_H_

#include <string>
#include <string_view>

#include "helper-common/core/lines.h"

namespace solibre::display {

inline constexpr HelperLines kLines{"process-helper"};

/// `process-helper: <path> is not ready`, the line of R8's wait that times out.
[[nodiscard]] std::string NotReadyMessage(std::string_view path);

/// `process-helper: display processes remain after 5 seconds`
[[nodiscard]] std::string ProcessesRemainMessage();

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_PROCESS_HELPER_CORE_MESSAGES_H_
