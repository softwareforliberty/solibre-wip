// A separator: a 1-unit line (toolkit-parts R28).
#ifndef SOLIBRE_TOOLKIT_SEPARATOR_H_
#define SOLIBRE_TOOLKIT_SEPARATOR_H_

// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <cstdint>
#include <expected>
#include <memory>
#include <string>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

namespace detail {
class SeparatorLine;
}  // namespace detail

/// Which way a separator runs.
enum class Orientation : std::uint8_t {
  /// Across its parent: a line 1 unit high, as the menu bar's bottom line.
  kHorizontal,
  /// Down its parent: a line 1 unit wide, between a toolbar's controls.
  kVertical,
};

/// A line 1 unit across and as long as its parent gives it, in the color role
/// `separator` unless set, with an inset at each end.
class SOLIBRE_TOOLKIT_EXPORT Separator final : public Widget {
 public:
  /// A separator running as `orientation` says, with no inset.
  explicit Separator(Orientation orientation = Orientation::kHorizontal);
  Separator(const Separator &) = delete;
  Separator &operator=(const Separator &) = delete;
  Separator(Separator &&) = delete;
  Separator &operator=(Separator &&) = delete;
  /// Takes the separator out of its window.
  ~Separator() override;

  /// The line's color: a color role or token of the theme, or `#rrggbb`, of
  /// at most 64 bytes.
  [[nodiscard]] std::expected<void, Error> SetColor(const std::string &color);
  /// The space left clear at the line's start (its left, or its top) and its
  /// end (its right, or its bottom): each a role or token of the theme, or 0 to
  /// 1,000 units.
  [[nodiscard]] std::expected<void, Error> SetInsets(const Metric &start,
                                                     const Metric &end);

 private:
  Orientation orientation_;
  std::unique_ptr<detail::SeparatorLine> line_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_SEPARATOR_H_
