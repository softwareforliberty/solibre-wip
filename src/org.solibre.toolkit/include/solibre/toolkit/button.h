// A button (toolkit-demo R27, R51).
#ifndef SOLIBRE_TOOLKIT_BUTTON_H_
#define SOLIBRE_TOOLKIT_BUTTON_H_

#include <expected>
#include <functional>
#include <memory>
#include <string>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/widget.h>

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

 private:
  std::unique_ptr<Label> text_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_BUTTON_H_
