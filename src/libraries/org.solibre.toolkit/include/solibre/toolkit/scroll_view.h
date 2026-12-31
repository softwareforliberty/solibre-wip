// A scroll view (toolkit-demo R27, R51).
#ifndef SOLIBRE_TOOLKIT_SCROLL_VIEW_H_
#define SOLIBRE_TOOLKIT_SCROLL_VIEW_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <concepts>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

/// The ways a scroll view scrolls.
enum class ScrollAxes : std::uint8_t {
  /// Down alone, with the content as wide as the view.
  kVertical,
  /// Across as well as down.
  kBoth,
};

/// A widget that shows part of one larger widget, which the user scrolls.
/// The content is laid out as wide as the view and as high as it needs, or,
/// in a two-way view, at its own width and height, and at least as large as
/// the view.
class SOLIBRE_TOOLKIT_EXPORT ScrollView final : public Widget {
 public:
  /// A scroll view with no content.
  ScrollView();
  ScrollView(const ScrollView &) = delete;
  ScrollView &operator=(const ScrollView &) = delete;
  ScrollView(ScrollView &&) = delete;
  ScrollView &operator=(ScrollView &&) = delete;
  /// Takes the scroll view and its content out of its window.
  ~ScrollView() override;

  /// Sets the content, which the view owns, in place of any it had, and gives
  /// a reference to it, or the rule that was broken. The content is destroyed
  /// when it fails.
  // jscpd:ignore-start (a constrained template, so it is declared in each class
  // that takes content)
  template <std::derived_from<Widget> W>
  [[nodiscard]] std::expected<std::reference_wrapper<W>, Error> SetContent(
      std::unique_ptr<W> content) {
    return detail::AsPlaced<W>(
        Place(std::unique_ptr<Widget>(std::move(content))));
  }
  // jscpd:ignore-end

  /// Scrolls, at the end of the app's turn after layout, to show `target` at
  /// the view's top, or as far as the content's end allows (toolkit-showcase
  /// R12); the last request of a turn wins. `Error::kOutOfRange` for a widget
  /// that is not inside the view.
  [[nodiscard]] std::expected<void, Error> ScrollTo(const Widget &target);

  /// Sets which ways the view scrolls, `kVertical` to begin with. A view set
  /// back to `kVertical` returns to its content's left edge.
  [[nodiscard]] std::expected<void, Error> SetAxes(ScrollAxes axes);

  /// Sets whether a change of the content's size, as when the app zooms, keeps
  /// the point at the view's center there, which it does not to begin with.
  [[nodiscard]] std::expected<void, Error> SetKeepsCenter(bool keeps);

 private:
  [[nodiscard]] std::expected<std::reference_wrapper<Widget>, Error> Place(
      std::unique_ptr<Widget> content);

  std::unique_ptr<Widget> content_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_SCROLL_VIEW_H_
