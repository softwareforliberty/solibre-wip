// The device helper's lines (R2, R3, R35).
#ifndef SOLIBRE_DISPLAY_DEVICE_HELPER_CORE_MESSAGES_H_
#define SOLIBRE_DISPLAY_DEVICE_HELPER_CORE_MESSAGES_H_

#include <string>
#include <string_view>

#include "helper-common/core/lines.h"

namespace solibre::display {

inline constexpr HelperLines kLines{"device-helper"};

/// `device-helper: <path> is not a folder`
[[nodiscard]] std::string NotAFolderMessage(std::string_view path);

/// `device-helper: cannot take back <path>: <reason>`
[[nodiscard]] std::string CannotTakeBackMessage(std::string_view path,
                                                std::string_view reason);

/// `device-helper: <path> was made after its start`, the line of R35's exit.
[[nodiscard]] std::string MadeAfterStartMessage(std::string_view path);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DEVICE_HELPER_CORE_MESSAGES_H_
