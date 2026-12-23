// What the stack sidebar reaches of a split view beyond the app's calls: the
// content bar, the divider's enabled state, the overlay and the watchers, each
// in a slot apart from the app's handlers (toolkit-showcase R10, R17 to R21).
// `SplitView` names this struct its one friend, so the tests reach them too.
#ifndef SOLIBRE_TOOLKIT_API_SPLIT_VIEW_ACCESS_H_
#define SOLIBRE_TOOLKIT_API_SPLIT_VIEW_ACCESS_H_

#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/split_view.h>
#include <solibre/toolkit/widget.h>

namespace solibre::toolkit::detail {

struct SplitViewAccess {
  /// Sets the strip above the content pane, or none for a null `bar`.
  [[nodiscard]] static std::expected<void, Error> SetContentBar(
      SplitView &split, std::unique_ptr<Widget> bar) {
    return split.SetContentBar(std::move(bar));
  }
  /// Shows the strip above the content pane, or hides it, whatever it holds.
  static void ShowContentBar(SplitView &split, bool shown) {
    split.ShowContentBar(shown);
  }
  /// Puts `sidebar` in the sidebar pane, which `SetSidebar` refuses once a
  /// stack sidebar is attached.
  [[nodiscard]] static std::expected<std::reference_wrapper<Widget>, Error>
  PlaceSidebar(SplitView &split, std::unique_ptr<Widget> sidebar) {
    return split.PlaceSidebar(std::move(sidebar));
  }
  /// Whether a stack sidebar is attached.
  [[nodiscard]] static bool IsAttached(const SplitView &split) {
    return split.attached_;
  }
  /// Marks that a stack sidebar is attached: the app's `SetSidebar` and
  /// `SetCollapsed` are refused from then on.
  static void MarkAttached(SplitView &split) { split.MarkAttached(); }
  /// Collapses the pane or expands it, which `SetCollapsed` refuses once a
  /// stack sidebar is attached.
  static void Collapse(SplitView &split, bool collapsed) {
    split.Collapse(collapsed);
  }
  /// Shows the pane at `width` units with its divider held there; its own
  /// width again for none.
  static void FixPaneWidth(SplitView &split, std::optional<int> width) {
    split.FixPaneWidth(width);
  }
  /// Sets whether the user can drag the divider.
  static void SetDividerEnabled(SplitView &split, bool enabled) {
    split.SetDividerEnabled(enabled);
  }
  /// Moves the sidebar into the overlay layer, or back into its pane.
  static void SetOverlaid(SplitView &split, bool overlaid) {
    split.SetOverlaid(overlaid);
  }
  /// Sets what hears the view's width, from the worker's `box-sized`.
  static void WatchWidth(SplitView &split, std::function<void(int)> watcher) {
    split.WatchWidth(std::move(watcher));
  }
  /// Sets what hears the width the user drags the pane to.
  static void WatchSidebarWidth(SplitView &split,
                                std::function<void(int)> watcher) {
    split.WatchSidebarWidth(std::move(watcher));
  }
  /// Sets what hears a click on the scrim behind the overlaid sidebar.
  static void WatchOverlayDismissed(SplitView &split,
                                    std::function<void()> watcher) {
    split.WatchOverlayDismissed(std::move(watcher));
  }
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_API_SPLIT_VIEW_ACCESS_H_
