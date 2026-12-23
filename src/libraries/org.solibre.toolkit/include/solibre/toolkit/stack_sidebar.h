// A stack sidebar: the sidebar of a page stack (toolkit-showcase R13 to R21).
#ifndef SOLIBRE_TOOLKIT_STACK_SIDEBAR_H_
#define SOLIBRE_TOOLKIT_STACK_SIDEBAR_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/sidebar_list.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

class Application;
class PageStack;
class ScrollView;
class SplitView;

/// A section of a page, which the page's row shows as a child row.
// A plain value: its members are its interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct SidebarSection {
  /// The child row's title.
  std::string title;
  /// Words other than the title that a search matches.
  std::vector<std::string> keywords;
  /// The scroll view that holds the section, which scrolls to `target` when
  /// the child row is chosen. Both outlive the stack sidebar.
  // A reference, so a section always has both (a lesson of the spike's review).
  // NOLINTNEXTLINE(cppcoreguidelines-avoid-const-or-ref-data-members)
  ScrollView &view;
  /// The widget in `view` that the child row scrolls to.
  // NOLINTNEXTLINE(cppcoreguidelines-avoid-const-or-ref-data-members)
  const Widget &target;
};

/// A page's row of the stack sidebar.
struct SidebarPage {
  /// The row's title.
  std::string title;
  /// The row's icon.
  RowIcon icon;
  /// The header the row sits under, which a page row under a header not yet
  /// shown starts; a row with none joins the group before it.
  std::optional<std::string> header;
  /// Words other than the title that a search matches.
  std::vector<std::string> keywords;
  /// The rows under this one, one per section of the page.
  std::vector<SidebarSection> children;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The sidebar of a split view that shows the pages of a page stack: page
/// rows under headers with children, a search field and footer rows, as a
/// list or as a strip of icons.
class SOLIBRE_TOOLKIT_EXPORT StackSidebar final : public Widget {
 public:
  /// Puts a stack sidebar in the sidebar pane of `split`, over `stack`, and
  /// gives it. `application`, `split` and `stack` outlive it, and `stack`
  /// stays in place. After this, `split` refuses `SetSidebar` and
  /// `SetCollapsed` with `Error::kNotPermitted`. `Error::kNotPermitted` for a
  /// split view that has one.
  [[nodiscard]] static std::expected<std::reference_wrapper<StackSidebar>,
                                     Error>
  Attach(Application &application, SplitView &split, PageStack &stack);
  StackSidebar(const StackSidebar &) = delete;
  StackSidebar &operator=(const StackSidebar &) = delete;
  StackSidebar(StackSidebar &&) = delete;
  StackSidebar &operator=(StackSidebar &&) = delete;
  /// Takes the sidebar out of its window, and its watchers off the split view
  /// and the page stack.
  ~StackSidebar() override;

  /// Sets the row of the page at `index` of the stack. `Error::kOutOfRange`
  /// for an index past the stack and for any row the list refuses: a title,
  /// keyword or icon outside its limits.
  [[nodiscard]] std::expected<void, Error> SetPage(std::size_t index,
                                                   SidebarPage page);
  /// Shows the page at `index`, which has a row, as a footer row in place of
  /// its row in the list. `Error::kOutOfRange` for a page with no row.
  [[nodiscard]] std::expected<void, Error> AddFooterPage(std::size_t index);
  /// Adds an action row to the footer: a click calls `handler` and selects
  /// nothing. `Error::kOutOfRange` for a title or icon the list refuses.
  [[nodiscard]] std::expected<void, Error> AddFooterAction(
      const std::string &title, const RowIcon &icon,
      std::function<void()> handler);
  /// Shows the search field, or hides it.
  void SetSearch(bool on);
  /// Sets what a click on a parent row's title does.
  void SetParentClick(ParentClick click);

 private:
  struct State;

  StackSidebar(Application &application, SplitView &split, PageStack &stack);

  std::unique_ptr<State> state_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_STACK_SIDEBAR_H_
