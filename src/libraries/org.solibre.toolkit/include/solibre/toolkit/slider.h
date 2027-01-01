// A slider, which picks a number from a range (canvas-slider R12 to R19).
#ifndef SOLIBRE_TOOLKIT_SLIDER_H_
#define SOLIBRE_TOOLKIT_SLIDER_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/separator.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

namespace detail {
struct PointerInput;
enum class Shares : std::uint8_t;
class SliderModel;
class SliderPart;
struct SliderSettings;
struct SliderState;
struct TickLook;
}  // namespace detail

/// On which sides of a slider its tick marks are: below a horizontal slider
/// and right of a vertical one, or on both.
enum class TickMarkSides : std::uint8_t { kOne, kBoth };
/// Which tick marks are longer than the rest.
enum class TickMarkLonger : std::uint8_t { kMiddleAndEnds, kMiddle, kNone };
/// The closest the centers of neighboring tick marks may be, in units; with
/// none, no mark is left out for being close.
enum class TickMarkDistance : std::uint8_t { k6, k8, k12, kNone };
/// Whether the track and knob stay in the middle of the slider with marks on
/// one side.
enum class TickMarkBar : std::uint8_t { kCentered, kNotCentered };
/// How strong the color of the tick marks is.
enum class TickMarkColor : std::uint8_t { kStrong, kMedium, kFaint };
/// The tick marks' length and gap from the knob, in units: 6 and 4, 4 and 2,
/// or 8 and 6.
enum class TickMarkSize : std::uint8_t { kRegular, kCompact, kAiry };
/// A tick mark's thickness, 1 or 2 units.
enum class TickMarkThickness : std::uint8_t { k1, k2 };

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
  /// Turns the tick marks on, every 10 percent of the range. They are lines
  /// beside the slider, which shows as many as its length has room for, once
  /// the app has heard it. `OnChanged` doesn't run.
  [[nodiscard]] std::expected<void, Error> SetTickMarks();
  /// Marks every `interval` of the slider's values, from the minimum, and one
  /// at the maximum, in place of any form before. `Error::kOutOfRange`,
  /// changing nothing, unless `interval` is finite and above 0. `OnChanged`
  /// doesn't run.
  [[nodiscard]] std::expected<void, Error> SetTickMarkInterval(double interval);
  /// Marks every `percentage` of the range, 100 being the whole range, in
  /// place of any form before. `Error::kOutOfRange`, changing nothing, unless
  /// `percentage` is finite and above 0. `OnChanged` doesn't run.
  [[nodiscard]] std::expected<void, Error> SetTickMarkPercentage(
      double percentage);
  /// `count` marks, both end marks counted, in place of any form before.
  /// `Error::kOutOfRange`, changing nothing, for fewer than 2. `OnChanged`
  /// doesn't run.
  [[nodiscard]] std::expected<void, Error> SetTickMarkCount(int count);
  /// Marks at `values` and no others, in any order, each once, in place of any
  /// form before. No values removes the marks. `Error::kOutOfRange`, changing
  /// nothing, for a value outside the range or more than 101 different ones.
  /// `OnChanged` doesn't run.
  [[nodiscard]] std::expected<void, Error> SetTickMarkValues(
      std::vector<double> values);
  /// Removes the tick marks, if any.
  [[nodiscard]] std::expected<void, Error> RemoveTickMarks();
  /// Which sides of the slider the marks are on; one to begin with. Kept
  /// whether the marks are on or not; `OnChanged` doesn't run.
  [[nodiscard]] std::expected<void, Error> SetTickMarkSides(
      TickMarkSides sides);
  /// Which marks are longer; the middle and the ends to begin with. Kept
  /// whether the marks are on or not; `OnChanged` doesn't run.
  [[nodiscard]] std::expected<void, Error> SetTickMarkLonger(
      TickMarkLonger longer);
  /// The closest neighboring marks may be; 6 units to begin with. Kept
  /// whether the marks are on or not; `OnChanged` doesn't run.
  [[nodiscard]] std::expected<void, Error> SetTickMarkDistance(
      TickMarkDistance distance);
  /// Whether the track and knob stay in the middle, which they do to begin
  /// with. Kept whether the marks are on or not; `OnChanged` doesn't run.
  [[nodiscard]] std::expected<void, Error> SetTickMarkBar(TickMarkBar bar);
  /// How strong the marks' color is; strong to begin with. Kept whether the
  /// marks are on or not; `OnChanged` doesn't run.
  [[nodiscard]] std::expected<void, Error> SetTickMarkColor(
      TickMarkColor color);
  /// How long the marks are, and how far from the knob; regular to begin
  /// with. Kept whether the marks are on or not; `OnChanged` doesn't run.
  [[nodiscard]] std::expected<void, Error> SetTickMarkSize(TickMarkSize size);
  /// How thick the marks are; 1 unit to begin with. Kept whether the marks
  /// are on or not; `OnChanged` doesn't run.
  [[nodiscard]] std::expected<void, Error> SetTickMarkThickness(
      TickMarkThickness thickness);
  /// Locks the knob to the tick marks, or unlocks it; off to begin with.
  /// While locked, the values allowed are the marks', those the slider has no
  /// room to show included, and the step decides nothing; with no marks the
  /// lock is kept and does nothing. The value moves to the nearest allowed
  /// one, and `OnChanged` doesn't run.
  [[nodiscard]] std::expected<void, Error> SetLocksToTickMarks(bool locks);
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
  // Takes `model`, whose marks may be others, and `look`, and sends what that
  // changes, the shares of the value when `shares` says. A refusal changes
  // nothing.
  [[nodiscard]] std::expected<void, Error> Update(
      const detail::SliderModel &model, const detail::TickLook &look,
      detail::Shares shares);
  // Sends what takes the boxes from `from` to `to`, up to the line of marks.
  [[nodiscard]] std::expected<void, Error> Send(
      const detail::SliderSettings &from, const detail::SliderSettings &to,
      detail::Shares shares);
  // Updates the slider with a copy of the marks' choices that `choose` changes.
  [[nodiscard]] std::expected<void, Error> Choose(
      const std::function<void(detail::TickLook &)> &choose);
  // Updates the slider with a copy of the model that `change` takes, so that a
  // refusal changes nothing.
  [[nodiscard]] std::expected<void, Error> ChangeMarks(
      const std::function<std::expected<void, Error>(detail::SliderModel &)>
          &change);
  // Swaps the line of tick marks, if what it should show has changed.
  [[nodiscard]] std::expected<void, Error> Redraw();
  // What the worker says of a press on the slider.
  void Point(const detail::PointerInput &input, bool vertical);
  // A key pressed while the slider has the focus: whether it takes it.
  [[nodiscard]] bool TakeKey(const Key &key);
  // Sends a value the user changed, then tells the app, which may destroy the
  // slider.
  void Changed();

  std::unique_ptr<detail::SliderState> state_;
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
