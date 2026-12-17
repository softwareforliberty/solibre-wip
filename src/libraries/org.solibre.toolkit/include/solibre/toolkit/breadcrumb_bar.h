// A breadcrumb bar: a row of segments, each a button (toolkit-parts R19).
#ifndef SOLIBRE_TOOLKIT_BREADCRUMB_BAR_H_
#define SOLIBRE_TOOLKIT_BREADCRUMB_BAR_H_

// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

/// A row of segments, each a button of its text, with `›` between them. With
/// more segments than the most shown (4 by default) it shows the first, a `…`
/// label, then the last most-shown-less-one, eliding by count and never by
/// width. A bar has no padding or height of its own: the toolbar or column it
/// is added to gives it room.
class SOLIBRE_TOOLKIT_EXPORT BreadcrumbBar final : public Widget {
 public:
  /// A bar with no segments, which shows nothing.
  BreadcrumbBar();
  BreadcrumbBar(const BreadcrumbBar &) = delete;
  BreadcrumbBar &operator=(const BreadcrumbBar &) = delete;
  BreadcrumbBar(BreadcrumbBar &&) = delete;
  BreadcrumbBar &operator=(BreadcrumbBar &&) = delete;
  /// Takes the bar out of its window, with its segments.
  ~BreadcrumbBar() override;

  /// Shows `texts`, each 1 to 255 bytes of display text, in place of the
  /// segments it had. `Error::kOutOfRange` for any other text, changing
  /// nothing.
  [[nodiscard]] std::expected<void, Error> SetSegments(
      std::vector<std::string> texts);
  /// Sets the most segments shown before it elides, 2 to 64.
  /// `Error::kOutOfRange` for any other number, changing nothing.
  [[nodiscard]] std::expected<void, Error> SetMostShown(int most);
  /// Sets what runs, on the thread of the event loop, when a segment other
  /// than the last is clicked, given its index among all the segments, those
  /// that are elided too. The handler may set the segments.
  void OnSegment(std::function<void(std::size_t index)> handler);

 private:
  // Builds the parts that show the segments again.
  [[nodiscard]] std::expected<void, Error> Rebuild();
  // Adds `part` after the others.
  [[nodiscard]] std::expected<void, Error> Append(std::unique_ptr<Widget> part);
  // The button of the segment, which tells `OnSegment` unless it is the last.
  [[nodiscard]] std::unique_ptr<Widget> SegmentButton(std::size_t index);

  std::vector<std::string> segments_;
  std::size_t most_shown_;
  std::function<void(std::size_t)> on_segment_;
  std::vector<std::unique_ptr<Widget>> parts_;
  std::vector<std::unique_ptr<Widget>> retired_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_BREADCRUMB_BAR_H_
