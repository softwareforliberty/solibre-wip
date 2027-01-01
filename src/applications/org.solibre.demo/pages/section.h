// What every page of the demo is made of (toolkit-showcase R29, R33): a scroll
// view of a column that holds the page's title, then its sections, a separator
// between each two, each a heading and a column of examples, one to a line.
#ifndef SOLIBRE_DEMO_PAGES_SECTION_H_
#define SOLIBRE_DEMO_PAGES_SECTION_H_

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/button.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/scroll_view.h>
#include <solibre/toolkit/widget.h>

#include "core/pages.h"
#include "demo_result.h"

namespace solibre::demo {

/// A built page: its scroll view, which the page stack takes, and the widget
/// each section's child row scrolls to, the section's heading, in order.
// A plain value: its members are its interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct BuiltPage {
  std::unique_ptr<toolkit::ScrollView> view;
  std::vector<const toolkit::Widget *> targets;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// A page under construction.
class PageBuilder {
 public:
  /// A page of the title of `spec` in `font.title` and `text.title`: the
  /// scroll view of a column padded 24, with a gap of 16 and a fill of
  /// `card.fill`. `spec` outlives the builder, which takes each section's
  /// title from it, in order.
  [[nodiscard]] static Result<PageBuilder> Make(const PageSpec &spec);

  /// Adds the next section of the spec to the page: a separator unless it is
  /// the first, its heading in `font.heading`, and gives the column its
  /// examples go in, 8 apart and stretched. `Error::kOutOfRange` when the
  /// spec has no more sections.
  [[nodiscard]] Result<std::reference_wrapper<toolkit::Column>> Section();

  /// The page, as built. `Error::kOutOfRange` when fewer sections were added
  /// than the spec has.
  [[nodiscard]] Result<BuiltPage> Finish() {
    if (added_ != spec_->sections.size()) {
      return std::unexpected(toolkit::Error::kOutOfRange);
    }
    return std::move(page_);
  }

 private:
  PageBuilder() = default;

  BuiltPage page_;
  const PageSpec *spec_ = nullptr;
  toolkit::Column *column_ = nullptr;
  // The sections added so far, which is the place of the next in the spec.
  std::size_t added_ = 0;
};

/// Adds the next section to `page`, and fills it with `fill`, which takes the
/// section's column and gives `Result<void>`.
template <typename Fill>
[[nodiscard]] Result<void> InSection(PageBuilder &page, Fill fill) {
  const auto section = page.Section();
  if (!section) {
    return std::unexpected(section.error());
  }
  return fill(section->get());
}

/// The page `spec` names: its scroll view and title, then `fill`, which adds
/// the sections to the builder it is given.
[[nodiscard]] Result<BuiltPage> BuildSections(
    const PageSpec &spec,
    const std::function<Result<void>(PageBuilder &)> &fill);

/// Adds to `section` a line of widgets that are variants of one thing, which
/// may shrink: a row, gap 8, its children centered.
[[nodiscard]] Result<std::reference_wrapper<toolkit::Row>> AddLine(
    toolkit::Column &section);

/// A line that starts with a name, for the widget the name is of to follow.
// A plain value: its members are its interface.
struct NamedLine {
  std::reference_wrapper<toolkit::Row>
      row;  // NOLINT(misc-non-private-member-variables-in-classes)
  std::reference_wrapper<toolkit::Label>
      label;  // NOLINT(misc-non-private-member-variables-in-classes)
};

/// Adds to `section` such a line, its label `name`, which keeps its width.
[[nodiscard]] Result<NamedLine> AddNamedLine(toolkit::Column &section,
                                             const std::string &name);

/// Adds to `section` a caption: the output of the widget above it, in
/// `text.secondary`, which wraps.
[[nodiscard]] Result<std::reference_wrapper<toolkit::Label>> AddCaption(
    toolkit::Column &section, const std::string &text);

/// Adds to `section` a line of text that wraps.
[[nodiscard]] Result<std::reference_wrapper<toolkit::Label>> AddParagraph(
    toolkit::Column &section, const std::string &text);

/// Adds to `section` a button `title` that calls `handler` when it is clicked,
/// on a line of its own, as wide as its text.
[[nodiscard]] Result<std::reference_wrapper<toolkit::Button>> AddButton(
    toolkit::Column &section, const std::string &title,
    std::function<void()> handler);

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_PAGES_SECTION_H_
