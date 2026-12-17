// What the About window says (toolkit-parts R33): its lines from the app's
// manifest values and the options it set. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_ABOUT_LINES_H_
#define SOLIBRE_TOOLKIT_CORE_ABOUT_LINES_H_

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include <solibre/toolkit/types.h>

namespace solibre::toolkit::detail {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// One line below the name: `text`, and for a link's line the URL that follows
/// it as a link.
struct AboutLine {
  std::string text;
  std::optional<std::string> url;
  /// Whether a link's line is too long for one line of the window, so that
  /// its URL goes under its text.
  bool stacked = false;
};

/// The most characters a link's line has to stay on one line of the window.
inline constexpr std::size_t kMostLinkLineChars = 40;

/// The window's content.
struct AboutLines {
  /// The window's title, `About <name>`.
  std::string title;
  /// The name shown above the lines.
  std::string name;
  /// The icon of the app's bundle, empty for the generic icon.
  std::string icon;
  /// The lines, in the order they are shown, none left for an absent value.
  std::vector<AboutLine> lines;
  /// The window's height in units: what the content needs, estimated from the
  /// lines' lengths, and at least `kLeastAboutHeight`.
  int height = 0;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The window's width, in units.
inline constexpr int kAboutWidth = 320;
/// The least height of the window, in units.
inline constexpr int kLeastAboutHeight = 220;

/// Whether every value `options` sets is as R31 ranges it: display text of 1
/// to 64 bytes for the name and license, 1 to 32 for the version and build, 1
/// to 64 for the developer, 1 to 255 for the summary, 1 to 128 for the
/// copyright, 1 to 512 for the credits, 1 to 255 for the icon, and 9 to 255
/// bytes starting `https://` for a link.
[[nodiscard]] bool AboutOptionsAreValid(const AboutOptions &options);

/// The window's lines for `values`, each replaced by what `options` sets: the
/// version, developer, summary, id, copyright, website, support, issues,
/// license and credits, as the spec's About window says, a value neither gives
/// left out.
[[nodiscard]] AboutLines MakeAboutLines(const AboutValues &values,
                                        const AboutOptions &options);

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_ABOUT_LINES_H_
