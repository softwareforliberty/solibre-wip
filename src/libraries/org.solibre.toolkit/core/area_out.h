// What the toolkit tells the worker of a text area it edits (file-tracking
// R40): a change of its text, or where its caret and anchor now are, kept in
// order until the window sends them. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_AREA_OUT_H_
#define SOLIBRE_TOOLKIT_CORE_AREA_OUT_H_

#include <cstddef>
#include <cstdint>
#include <string>

namespace solibre::toolkit::detail {

// A plain value that one call reads.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// One message of an area's: when `change`, `[start, end)` of the text the
/// worker holds at `after` replaced by `text`, giving the text of `serial`;
/// else only the caret and the anchor. Both say where they are after it.
struct AreaOut {
  bool change = false;
  std::uint32_t serial = 0;
  std::uint32_t after = 0;
  std::size_t start = 0;
  std::size_t end = 0;
  std::string text;
  std::size_t caret = 0;
  std::size_t anchor = 0;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_AREA_OUT_H_
