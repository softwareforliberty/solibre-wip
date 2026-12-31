// A slider, which picks a number from a range (canvas-slider R12 to R19).
#ifndef SOLIBRE_TOOLKIT_SLIDER_H_
#define SOLIBRE_TOOLKIT_SLIDER_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <expected>
#include <functional>
#include <memory>
#include <optional>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/separator.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

namespace detail {
struct PointerInput;
class SliderModel;
class SliderPart;
}  // namespace detail

/// A track with a knob that the user drags, or moves by keys, to pick a
/// number from a range. The app holds the value: it is drawn only once the app
/// has sent it. The minimum is at the left of a horizontal slider and at the
/// bottom of a vertical one. An `auto` size is 160 units along and 24 across.
/// Its name comes from its linked labels or `SetLabel`.
///
/// The values allowed are every number from the minimum to the maximum; with a
/// step, the minimum plus each whole multiple of the step that isn't above the
/// maximum, and the maximum itself.
class SOLIBRE_TOOLKIT_EXPORT Slider final : public Widget {
 public:
  /// A slider at `value` of `minimum` to `maximum`, with no step, or
  /// `Error::kOutOfRange` when a number isn't finite, the minimum isn't below
  /// the maximum, or the value is outside them.
  [[nodiscard]] static std::expected<std::unique_ptr<Slider>, Error> Make(
      double minimum, double maximum, double value,
      Orientation orientation = Orientation::kHorizontal);
  Slider(const Slider &) = delete;
  Slider &operator=(const Slider &) = delete;
  Slider(Slider &&) = delete;
  Slider &operator=(Slider &&) = delete;
  /// Takes the slider out of its window.
  ~Slider() override;

  /// Sets the range; the value moves to the nearest allowed one, and
  /// `OnChanged` doesn't run. `Error::kOutOfRange`, changing nothing, when a
  /// number isn't finite, the minimum isn't below the maximum, or the range is
  /// smaller than the step.
  [[nodiscard]] std::expected<void, Error> SetRange(double minimum,
                                                    double maximum);
  /// Sets the step, or removes it with none; the value moves to the nearest
  /// allowed one, and `OnChanged` doesn't run. `Error::kOutOfRange`, changing
  /// nothing, for a step that isn't finite, isn't above 0, or is above the
  /// maximum less the minimum.
  [[nodiscard]] std::expected<void, Error> SetStep(std::optional<double> step);
  /// Sets the value, to the nearest allowed one; `OnChanged` doesn't run.
  /// `Error::kOutOfRange`, changing nothing, for a value outside the range or
  /// not finite.
  [[nodiscard]] std::expected<void, Error> SetValue(double value);
  /// The value.
  [[nodiscard]] double Value() const;
  /// Sets what runs, on the thread of the event loop, once for each change the
  /// user makes to the value, which `Value` then gives. A value the handler
  /// sets with `SetValue` is the one drawn. A handler may destroy the slider.
  void OnChanged(std::function<void(double value)> handler);

 private:
  Slider(const detail::SliderModel &model, Orientation orientation);
  // Sends the grow factors that draw the value of `model`.
  [[nodiscard]] std::expected<void, Error> Show(
      const detail::SliderModel &model);
  // Takes `model` as the slider's, once its value is sent.
  [[nodiscard]] std::expected<void, Error> Keep(
      const detail::SliderModel &model);
  // What the worker says of a press on the slider, `down` for a vertical one.
  void Point(const detail::PointerInput &input, bool down);
  // A key pressed while the slider has the focus: whether it takes it.
  [[nodiscard]] bool Press(const Key &key);
  // Sends a value the user changed, then tells the app, which may destroy the
  // slider.
  void Changed();

  std::unique_ptr<detail::SliderModel> model_;
  std::function<void(double)> on_changed_;
  // The track's line and, over it, the knob's, before the parts they hold, so
  // that each part goes before its line.
  std::unique_ptr<detail::SliderPart> track_line_;
  std::unique_ptr<detail::SliderPart> knob_line_;
  // The track, filled from the minimum to the knob's center, and the rest.
  std::unique_ptr<detail::SliderPart> filled_;
  std::unique_ptr<detail::SliderPart> unfilled_;
  // The space between the minimum's end and the knob, the knob, and the space
  // to the maximum's end.
  std::unique_ptr<detail::SliderPart> space_below_;
  std::unique_ptr<detail::SliderPart> knob_;
  std::unique_ptr<detail::SliderPart> space_above_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_SLIDER_H_
