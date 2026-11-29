// What an About window shows (desktop R39, About windows): the system's
// information, read once by the program, and the lines of each About. Pure.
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

/// What an About window shows: its title, its heading, the lines under it and,
/// for an app's, the folder and name of its icon (empty for none).
struct AboutContent {
  std::string title;
  std::string heading;
  std::vector<std::string> lines;
  /// Whether the About is an app's, which shows its icon.
  bool app = false;
  std::string bundle;
  std::string icon;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The edition id of the last `solibre.edition=` of a kernel command line, or
/// empty when it has none.
[[nodiscard]] std::string EditionOf(std::string_view command_line);

/// About Solibre: `Solibre`, then `Edition <edition>`, left out when there is
/// no edition, and `Linux <release> <machine>`.
[[nodiscard]] AboutContent SystemAbout(const SystemInfo &info);

/// About an app: its name, its id under it and its icon.
[[nodiscard]] AboutContent AppAbout(std::string_view name, std::string_view id,
                                    std::string_view bundle,
                                    std::string_view icon);

}  // namespace solibre::desktop

#endif  // SOLIBRE_DESKTOP_CORE_ABOUT_CONTENT_H_
