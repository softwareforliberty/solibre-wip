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
/// room there is, and the switch, 40 by 24 units. The scene worker draws it
/// and sends the app its clicks, Space pressed on it among them; the toolkit,
/// which holds the state, turns the switch over as it handles each. So a busy
/// or hung app's switch doesn't move until the app answers.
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
  /// Sets whether the switch is on, which is sent at the next commit. A click
  /// the app handles later acts on this state.
  [[nodiscard]] std::expected<void, Error> SetOn(bool on);
  /// Whether the switch is on: what the app last set, turned over by each
  /// click it has handled since.
  [[nodiscard]] bool IsOn() const;
  /// Sets what runs, on the thread of the event loop, when the user's clicks
  /// leave the switch in a state other than the one last set or last heard
  /// here, given the new state, which `IsOn` then gives. It runs once for all
  /// the clicks that wait when the loop reads, after the last.
  void OnFlipped(std::function<void(bool on)> handler);

 private:
  std::unique_ptr<Label> text_;
  std::unique_ptr<detail::SwitchTrack> track_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_SWITCH_H_
