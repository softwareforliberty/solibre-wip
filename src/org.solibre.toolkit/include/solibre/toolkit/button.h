// A button (toolkit-demo R27, R51).
#ifndef SOLIBRE_TOOLKIT_BUTTON_H_
#define SOLIBRE_TOOLKIT_BUTTON_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <concepts>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

class Label;

/// A button with a text, in the theme's button look.
class SOLIBRE_TOOLKIT_EXPORT Button final : public Widget {
 public:
  /// A button showing `text`.
  explicit Button(const std::string &text);
  Button(const Button &) = delete;
  Button &operator=(const Button &) = delete;
  Button(Button &&) = delete;
  Button &operator=(Button &&) = delete;
  /// Takes the button out of its window.
  ~Button() override;

  /// Sets the button's text: at most 4,096 bytes. It is also the label
  /// assistive tools read, up to 256 bytes, unless `SetLabel` has said
  /// otherwise.
  [[nodiscard]] std::expected<void, Error> SetText(std::string text);
  /// Sets whether the button takes presses.
  [[nodiscard]] std::expected<void, Error> SetEnabled(bool enabled);
  /// Sets what runs, on the thread of the event loop, when the button is
  /// clicked: pressed and released on it.
  void OnClicked(std::function<void()> handler);
  /// As above, and the handler is given the click's count: how many clicks in
  /// a row on this button, each pressed within 500 ms of the one before, so 1
  /// for a click and 2 for the second of a double click (1 to 255). A click
  /// is delivered at once, never held back to see whether a second follows. It
  /// replaces any handler set by the form above, and either replaces this one.
  void OnClicked(std::function<void(std::uint32_t count)> handler);
  /// Sets what runs, on the thread of the event loop, when the pointer comes
  /// onto the button (true) and when it leaves (false); none stops it.
  [[nodiscard]] std::expected<void, Error> OnHovered(
      std::function<void(bool)> handler);

  /// The button's fill: a colour role or token of the theme, or `#rrggbb`. A
  /// fill that is a role gives `<role>.hover`, `<role>.pressed` and
  /// `<role>.disabled` for the states the theme defines them for.
  [[nodiscard]] std::expected<void, Error> SetFill(const std::string &colour);
  /// The radius of the button's corners.
  [[nodiscard]] std::expected<void, Error> SetRadius(const Metric &radius);
  /// The space between the button's edges and its content, side by side.
  [[nodiscard]] std::expected<void, Error> SetPadding(const Metric &top,
                                                      const Metric &right,
                                                      const Metric &bottom,
                                                      const Metric &left);

  /// Sets the button's content, which the button owns, in place of its text
  /// or the content it had, such as a `Row` of an image and a label, and
  /// gives a reference to it, or the rule that was broken: a control
  /// anywhere in it gives `kControlUnderButton`. `SetText` replaces it with
  /// the text again. The content is destroyed when it fails.
  // jscpd:ignore-start (a constrained template, so it is declared in each class
  // that takes content)
  template <std::derived_from<Widget> W>
  [[nodiscard]] std::expected<std::reference_wrapper<W>, Error> SetContent(
      std::unique_ptr<W> content) {
    return detail::AsPlaced<W>(
        Place(std::unique_ptr<Widget>(std::move(content))));
  }
  // jscpd:ignore-end

 private:
  [[nodiscard]] std::expected<std::reference_wrapper<Widget>, Error> Place(
      std::unique_ptr<Widget> content);

  std::unique_ptr<Label> text_;
  std::unique_ptr<Widget> content_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_BUTTON_H_
