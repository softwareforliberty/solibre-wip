// A slider (image-editor R4, R5, R8).
#ifndef SOLIBRE_TOOLKIT_SLIDER_H_
#define SOLIBRE_TOOLKIT_SLIDER_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <expected>
#include <functional>
#include <memory>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

/// A knob on a track, 160 by 24 units, holding a whole number from `min` to
/// `max`. The scene worker moves the knob at once when the user presses on the
/// track, drags or uses the arrow, Home and End keys, and tells the app, which
/// may set the value again.
class SOLIBRE_TOOLKIT_EXPORT Slider final : public Widget {
 public:
  /// A slider of `min` to `max`, each -32,768 to 32,767 with `min` below
  /// `max`, holding `value`, which is clamped into the range; or
  /// `Error::kOutOfRange`.
  [[nodiscard]] static std::expected<std::unique_ptr<Slider>, Error> Make(
      int min, int max, int value);
  Slider(const Slider &) = delete;
  Slider &operator=(const Slider &) = delete;
  Slider(Slider &&) = delete;
  Slider &operator=(Slider &&) = delete;
  /// Takes the slider out of its window.
  ~Slider() override;

  /// Sets the range, as `Make` takes it, and clamps the value into it; else
  /// `Error::kOutOfRange`, changing nothing.
  [[nodiscard]] std::expected<void, Error> SetRange(int min, int max);
  /// Sets the value, clamped into the range, which is sent at the next commit
  /// with the latest move the app has heard of, so a move the app has not
  /// heard of yet is not undone.
  [[nodiscard]] std::expected<void, Error> SetValue(int value);
  /// The value: the user's latest move the app has heard of, or what the app
  /// last set.
  [[nodiscard]] int Value() const;
  /// Sets whether the slider takes input.
  [[nodiscard]] std::expected<void, Error> SetEnabled(bool enabled);
  /// Sets what runs, on the thread of the event loop, when the user moves the
  /// slider to a value other than the one `Value` gave, given the new value,
  /// which `Value` then gives. Of the moves that wait when the loop reads, only
  /// the last is heard.
  void OnChanged(std::function<void(int value)> handler);

 private:
  explicit Slider(std::unique_ptr<detail::WidgetNode> node);
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_SLIDER_H_
