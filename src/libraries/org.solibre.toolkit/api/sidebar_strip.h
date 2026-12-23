// The compact strip of a stack sidebar: a column of icon buttons, one for each
// row of the stack sidebar's one row table that a strip shows, with a tooltip
// beside the strip (toolkit-showcase R17).
#ifndef SOLIBRE_TOOLKIT_API_SIDEBAR_STRIP_H_
#define SOLIBRE_TOOLKIT_API_SIDEBAR_STRIP_H_

// jscpd:ignore-start (each header names the headers it uses, as the include
// check asks)
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/sidebar_list.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit::detail {

/// How wide the pane is while the stack sidebar is compact.
inline constexpr int kStripWidth = 48;

/// What a row of the strip is.
enum class StripKind : unsigned char { kSearch, kPage, kFooter, kSeparator };

/// A row of the strip.
// Plain values that the stack sidebar sets and reads.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct StripRow {
  /// What the row is.
  StripKind kind = StripKind::kPage;
  /// The row's title, which is its tooltip.
  std::string title;
  /// The row's icon; a separator has none.
  std::optional<RowIcon> icon;
  /// The index of the page, for a page row, or of the footer row.
  std::size_t index = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The icon buttons that fill a column of the stack sidebar.
class SidebarStrip {
 public:
  /// A strip that fills `column`, whose tooltips show beside `beside`; both
  /// outlive it.
  SidebarStrip(Application &application, Column &column, const Widget &beside);

  /// Replaces the buttons with one for each row, or a line of the strip's
  /// width for a separator. A click on a button gives `clicked` its row and
  /// the button.
  void Set(const std::vector<StripRow> &rows,
           std::function<void(const StripRow &, const Widget &)> clicked);
  /// Fills the buttons of the rows `filled` says are, and no other.
  void Fill(const std::function<bool(const StripRow &)> &filled);
  /// The search button, none when the strip has not one.
  [[nodiscard]] const Widget *SearchButton() const;

 private:
  // A button of the strip and the row it stands for.
  // A plain value that the strip reads.
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  struct Entry {
    StripRow row;
    Button *button = nullptr;
  };
  // NOLINTEND(misc-non-private-member-variables-in-classes)

  void Click(std::size_t at) const;

  Application *application_;
  Column *column_;
  const Widget *beside_;
  std::function<void(const StripRow &, const Widget &)> clicked_;
  std::vector<Entry> entries_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_API_SIDEBAR_STRIP_H_
