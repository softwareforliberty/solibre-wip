// A split view: a sidebar pane and a content pane side by side
// (toolkit-showcase R9, R10).
#ifndef SOLIBRE_TOOLKIT_SPLIT_VIEW_H_
#define SOLIBRE_TOOLKIT_SPLIT_VIEW_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <concepts>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

namespace detail {
struct SplitViewAccess;
}  // namespace detail

/// A sidebar pane and a content pane side by side, with a 1-unit `separator`
/// divider between them that the user drags. The sidebar pane is 200 units
/// wide unless set, kept within 160 and 320 units unless the app sets other
/// limits. The sidebar pane can be collapsed, taking no width and showing no
/// divider. The scene worker draws the divider and sends the app its drags; the
/// toolkit, which holds the width, sets it, so a busy or hung app's divider
/// doesn't move until the app answers.
class SOLIBRE_TOOLKIT_EXPORT SplitView final : public Widget {
 public:
  /// A split view with empty panes.
  SplitView();
  SplitView(const SplitView &) = delete;
  SplitView &operator=(const SplitView &) = delete;
  SplitView(SplitView &&) = delete;
  SplitView &operator=(SplitView &&) = delete;
  /// Takes the view out of its window, with its panes.
  ~SplitView() override;

  /// Sets the sidebar pane's content, which the view owns, in place of any it
  /// had, and gives a reference to it. The error of a rule `content` breaks;
  /// `Error::kNotPermitted` once a stack sidebar is attached; the content is
  /// destroyed then.
  // jscpd:ignore-start (a constrained template, so it is declared in each class
  // that takes content)
  template <std::derived_from<Widget> W>
  [[nodiscard]] std::expected<std::reference_wrapper<W>, Error> SetSidebar(
      std::unique_ptr<W> content) {
    if (attached_) {
      return std::unexpected(Error::kNotPermitted);
    }
    return detail::AsPlaced<W>(
        PlaceSidebar(std::unique_ptr<Widget>(std::move(content))));
  }
  /// Sets the content pane's content, which the view owns, in place of any it
  /// had, and gives a reference to it. The error of a rule `content` breaks;
  /// `Error::kNotPermitted` once a stack sidebar is attached, whose page stack
  /// the content holds; the content is destroyed then.
  template <std::derived_from<Widget> W>
  [[nodiscard]] std::expected<std::reference_wrapper<W>, Error> SetContent(
      std::unique_ptr<W> content) {
    if (attached_) {
      return std::unexpected(Error::kNotPermitted);
    }
    return detail::AsPlaced<W>(
        PlaceContent(std::unique_ptr<Widget>(std::move(content))));
  }
  // jscpd:ignore-end

  /// Sets the sidebar pane's width, 0 to 4,096 units, within the limits.
  /// `Error::kOutOfRange` for a width outside the limits.
  [[nodiscard]] std::expected<void, Error> SetSidebarWidth(int width);
  /// The sidebar pane's full width.
  [[nodiscard]] int SidebarWidth() const;
  /// Sets the least and most the sidebar pane is dragged to, 0 to 4,096 units,
  /// the least not above the most; the pane's width moves into them if it is
  /// outside. `Error::kOutOfRange` otherwise.
  [[nodiscard]] std::expected<void, Error> SetSidebarLimits(int least,
                                                            int most);
  /// Sets what runs, on the thread of the event loop, once for each change of
  /// the width by a drag of the divider, given the width, which `SidebarWidth`
  /// then gives.
  void OnSidebarWidth(std::function<void(int)> handler);
  /// Collapses the sidebar pane, or expands it at its last width.
  /// `Error::kNotPermitted` once a stack sidebar is attached, whose mode alone
  /// collapses and expands it.
  [[nodiscard]] std::expected<void, Error> SetCollapsed(bool collapsed);

 private:
  friend struct detail::SplitViewAccess;

  struct Layers;

  [[nodiscard]] std::expected<std::reference_wrapper<Widget>, Error>
  PlaceSidebar(std::unique_ptr<Widget> content);
  [[nodiscard]] std::expected<std::reference_wrapper<Widget>, Error>
  PlaceContent(std::unique_ptr<Widget> content);

  // What the stack sidebar does to the panes, in slots apart from the app's
  // calls (R17 to R21).
  // Sets the strip above the content pane, which holds the menu button; none
  // for a null `bar`.
  [[nodiscard]] std::expected<void, Error> SetContentBar(
      std::unique_ptr<Widget> bar);
  // Shows the strip above the content pane or hides it, whatever it holds.
  void ShowContentBar(bool shown);
  // Marks that a stack sidebar is attached, which alone sets the pane's
  // sidebar and collapse from then on (R10).
  void MarkAttached();
  // Collapses the pane or expands it, as the stack sidebar's mode says, which
  // the app's `SetCollapsed` may not once a stack sidebar is attached.
  void Collapse(bool collapsed);
  // Shows the pane at `width` units, and holds its divider there, in place of
  // its width; its width again for none.
  void FixPaneWidth(std::optional<int> width);
  // Whether the user can drag the divider, which shows no resize cursor while
  // not.
  void SetDividerEnabled(bool enabled);
  // Moves the sidebar between the pane and the overlay layer, which shows a
  // scrim behind it.
  void SetOverlaid(bool overlaid);
  // What hears the view's width, the pane's width and a click on the scrim.
  void WatchWidth(std::function<void(int)> watcher);
  void WatchSidebarWidth(std::function<void(int)> watcher);
  void WatchOverlayDismissed(std::function<void()> watcher);
  // Sends the pane's width, limits and enabled state to the divider.
  void Apply();

  std::unique_ptr<Layers> layers_;
  std::function<void(int)> on_width_;
  bool attached_ = false;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_SPLIT_VIEW_H_
