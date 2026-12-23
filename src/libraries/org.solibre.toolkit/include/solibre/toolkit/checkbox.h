// A checkbox (toolkit-showcase R22).
#ifndef SOLIBRE_TOOLKIT_CHECKBOX_H_
#define SOLIBRE_TOOLKIT_CHECKBOX_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

class Label;

/// The state of a checkbox.
enum class CheckState : std::uint8_t {
  kOff,
  kOn,
  kMixed,
};

/// A 16 by 16 box and a text beside it. The scene worker flips it at once when
/// the box or the text is clicked or Space is pressed on it: off to on, on to
/// off, mixed to on. It tells the app, which may set the state again.
class SOLIBRE_TOOLKIT_EXPORT Checkbox final : public Widget {
 public:
  /// An off checkbox beside `text`, which holds at most 4,096 bytes.
  explicit Checkbox(const std::string &text);
  Checkbox(const Checkbox &) = delete;
  Checkbox &operator=(const Checkbox &) = delete;
  Checkbox(Checkbox &&) = delete;
  Checkbox &operator=(Checkbox &&) = delete;
  /// Takes the checkbox out of its window.
  ~Checkbox() override;

  /// Sets the text beside the box, which is also the label assistive tools
  /// read. `Error::kOutOfRange` for a text of over 4,096 bytes or one that is
  /// not display text, changing nothing.
  [[nodiscard]] std::expected<void, Error> SetText(std::string text);
  /// Sets the state, which is sent at the next commit with the latest flip the
  /// app has heard of, so a flip it has not heard of yet is not undone.
  [[nodiscard]] std::expected<void, Error> SetState(CheckState state);
  /// The state: the user's latest flip the app has heard of, or what the app
  /// last set.
  [[nodiscard]] CheckState State() const;
  /// Sets whether the checkbox takes flips.
  [[nodiscard]] std::expected<void, Error> SetEnabled(bool enabled);
  /// Sets what runs, on the thread of the event loop, when the user flips the
  /// checkbox, given the new state, which `State` then gives.
  void OnToggled(std::function<void(CheckState state)> handler);

 private:
  std::unique_ptr<Label> text_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_CHECKBOX_H_
