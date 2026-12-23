// A scroll view (toolkit-demo R27, R51).
#ifndef SOLIBRE_TOOLKIT_SCROLL_VIEW_H_
#define SOLIBRE_TOOLKIT_SCROLL_VIEW_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <concepts>
#include <expected>
#include <functional>
#include <memory>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

/// A widget that shows part of one larger widget, which the user scrolls.
/// The content is laid out as wide as the view and as high as it needs.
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

 private:
  [[nodiscard]] std::expected<std::reference_wrapper<Widget>, Error> Place(
      std::unique_ptr<Widget> content);

  std::unique_ptr<Widget> content_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_SCROLL_VIEW_H_
