// The lines a helper writes to its stderr, which is the kernel log: the
// prefix is the helper's name, set in one place per helper. Pure.
#ifndef SOLIBRE_DISPLAY_HELPER_COMMON_CORE_LINES_H_
#define SOLIBRE_DISPLAY_HELPER_COMMON_CORE_LINES_H_

#include <string>
#include <string_view>

namespace solibre::display {

// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that each helper defines once, as `kLines`.
struct HelperLines {
  std::string_view program;

  /// `<program>: <text>`
  [[nodiscard]] std::string Prefixed(std::string_view text) const;
  /// `<program>: <what failed>: <reason>`
  [[nodiscard]] std::string Failure(std::string_view what,
                                    std::string_view reason) const;
  /// `<program>: <path> is a folder`
  [[nodiscard]] std::string IsAFolder(std::string_view path) const;
  /// `<program>: cannot create <path>: <reason>`
  [[nodiscard]] std::string CannotCreate(std::string_view path,
                                         std::string_view reason) const;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_HELPER_COMMON_CORE_LINES_H_
