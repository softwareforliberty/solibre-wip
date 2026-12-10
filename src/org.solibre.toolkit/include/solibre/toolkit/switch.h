// A switch (system-settings R14, R28).
#ifndef SOLIBRE_TOOLKIT_SWITCH_H_
#define SOLIBRE_TOOLKIT_SWITCH_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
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

namespace detail {
class SwitchTrack;
}  // namespace detail

/// A text and a switch that is on or off: a row of the text, which takes the
/// room there is, and the switch, 40 by 24 units. The scene worker flips the
/// switch at once when it is clicked or Space is pressed on it, and tells the
/// app, which may set the state again.
class SOLIBRE_TOOLKIT_EXPORT Switch final : public Widget {
 public:
  /// An off switch beside `text`.
  explicit Switch(const std::string &text);
  Switch(const Switch &) = delete;
  Switch &operator=(const Switch &) = delete;
  Switch(Switch &&) = delete;
  Switch &operator=(Switch &&) = delete;
  /// Takes the switch out of its window.
  ~Switch() override;

  /// Sets the text beside the switch: at most 4,096 bytes. It is also the
  /// label assistive tools read, up to 256 bytes.
  [[nodiscard]] std::expected<void, Error> SetText(std::string text);
  /// Sets whether the switch is on, which is sent at the next commit with the
  /// latest flip the app has heard of, so a flip the app has not heard of
  /// yet is not undone.
  [[nodiscard]] std::expected<void, Error> SetOn(bool on);
  /// Whether the switch is on: the user's latest flip the app has heard of,
  /// or what the app last set.
  [[nodiscard]] bool IsOn() const;
  /// Sets whether the switch takes flips.
  [[nodiscard]] std::expected<void, Error> SetEnabled(bool enabled);
  /// Sets what runs, on the thread of the event loop, when the user flips the
  /// switch to a state other than the one `IsOn` gave, given the new state,
  /// which `IsOn` then gives. Of the flips that wait when the loop reads, only
  /// the last is heard.
  void OnFlipped(std::function<void(bool on)> handler);

 private:
  std::unique_ptr<Label> text_;
  std::unique_ptr<detail::SwitchTrack> track_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_SWITCH_H_
