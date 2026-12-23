// What every page of the demo is made of (toolkit-showcase R29, R33): a scroll
// view of a column that holds the page's title, then its sections, a separator
// between each two, each a heading and a column of examples, one to a line.
#ifndef SOLIBRE_DEMO_PAGES_SECTION_H_
#define SOLIBRE_DEMO_PAGES_SECTION_H_

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <solibre/toolkit/button.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/scroll_view.h>
#include <solibre/toolkit/widget.h>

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
  /// A page of the title `title` in `font.title` and `text.title`: the scroll
  /// view of a column padded 24, with a gap of 16 and a fill of `card.fill`.
  [[nodiscard]] static Result<PageBuilder> Make(const std::string &title);

  /// Adds a section to the page: a separator unless it is the first, its
  /// heading `title` in `font.heading`, and gives the column its examples go
  /// in, 8 apart and stretched.
  [[nodiscard]] Result<std::reference_wrapper<toolkit::Column>> Section(
      const std::string &title);

  /// The page, as built.
  [[nodiscard]] BuiltPage Finish() { return std::move(page_); }

 private:
  PageBuilder() = default;

  BuiltPage page_;
  toolkit::Column *column_ = nullptr;
  bool first_ = true;
};

/// Adds the section `title` to `page`, and fills it with `fill`, which takes
/// the section's column and gives `Result<void>`.
template <typename Fill>
[[nodiscard]] Result<void> InSection(PageBuilder &page,
                                     const std::string &title, Fill fill) {
  const auto section = page.Section(title);
  if (!section) {
    return std::unexpected(section.error());
  }
  return fill(section->get());
}

/// Adds to `section` a line of widgets that are variants of one thing, which
/// may shrink: a row, gap 8, its children centered.
[[nodiscard]] Result<std::reference_wrapper<toolkit::Row>> AddLine(
    toolkit::Column &section);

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
