// The lines the helper writes to its stderr, which is the kernel log: R2's
// three folder messages and the non-fatal take-back line. The system edge
// gives the reason text (`strerror`), as the core does no system call.
#ifndef SOLIBRE_DISPLAY_SEAT_HELPER_CORE_MESSAGES_H_
#define SOLIBRE_DISPLAY_SEAT_HELPER_CORE_MESSAGES_H_

#include <string>
#include <string_view>

namespace solibre::display {

/// `seat-helper: <path> is not a folder`
[[nodiscard]] std::string NotAFolderMessage(std::string_view path);

/// `seat-helper: <path> is a folder`
[[nodiscard]] std::string IsAFolderMessage(std::string_view path);

/// `seat-helper: cannot create <path>: <reason>`
[[nodiscard]] std::string CannotCreateMessage(std::string_view path,
                                              std::string_view reason);

/// `seat-helper: cannot take back <path>: <reason>`
[[nodiscard]] std::string CannotTakeBackMessage(std::string_view path,
                                                std::string_view reason);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SEAT_HELPER_CORE_MESSAGES_H_
