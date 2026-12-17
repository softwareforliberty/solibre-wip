// What About Solibre shows (desktop R39, About windows): the system's
// information, read once by the program, and its lines. An app shows its own
// About (toolkit-parts R33). Pure.
#ifndef SOLIBRE_DESKTOP_CORE_ABOUT_CONTENT_H_
#define SOLIBRE_DESKTOP_CORE_ABOUT_CONTENT_H_

#include <string>
#include <string_view>
#include <vector>

namespace solibre::desktop {

/// What About Solibre shows of the system.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the views read.
struct SystemInfo {
  std::string edition;
  std::string release;
  std::string machine;
};

/// What About Solibre's window shows: its title, its heading and the lines
/// under it.
struct AboutContent {
  std::string title;
  std::string heading;
  std::vector<std::string> lines;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The edition id of the last `solibre.edition=` of a kernel command line, or
/// empty when it has none.
[[nodiscard]] std::string EditionOf(std::string_view command_line);

/// About Solibre: `Solibre`, then `Edition <edition>`, left out when there is
/// no edition, and `Linux <release> <machine>`.
[[nodiscard]] AboutContent SystemAbout(const SystemInfo &info);

}  // namespace solibre::desktop

#endif  // SOLIBRE_DESKTOP_CORE_ABOUT_CONTENT_H_
