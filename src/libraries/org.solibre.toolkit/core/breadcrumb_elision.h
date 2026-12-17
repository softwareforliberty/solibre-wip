// Which segments of a breadcrumb bar are shown (toolkit-parts R19). Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_BREADCRUMB_ELISION_H_
#define SOLIBRE_TOOLKIT_CORE_BREADCRUMB_ELISION_H_

#include <cstddef>
#include <vector>

namespace solibre::toolkit::detail {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// One part of the bar: a segment, or the `…` for those left out.
struct BreadcrumbPart {
  /// Whether it is the `…`.
  bool ellipsis = false;
  /// The segment's index among all the segments; 0 for the `…`.
  std::size_t index = 0;

  /// Whether both parts are the same.
  bool operator==(const BreadcrumbPart &other) const = default;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The parts of a bar of `count` segments that shows at most `most_shown`:
/// every segment when they fit, else the first, the `…`, then the last
/// `most_shown` less one, by count and never by width. `most_shown` is at
/// least 2.
[[nodiscard]] std::vector<BreadcrumbPart> BreadcrumbElision(
    std::size_t count, std::size_t most_shown);

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_BREADCRUMB_ELISION_H_
