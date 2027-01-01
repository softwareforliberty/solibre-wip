// The rules of a slider's value (canvas-slider R12 to R16): its range and
// step, and what the app's calls and the user's input make of the value. The
// app holds it, and the worker only draws it (R1). Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_SLIDER_MODEL_H_
#define SOLIBRE_TOOLKIT_CORE_SLIDER_MODEL_H_

#include <cstdint>
#include <expected>
#include <optional>

#include <solibre/toolkit/error.h>

#include "mark_values.h"

namespace solibre::toolkit::detail {

/// Which way a slider runs. The public `Orientation` is a widget header's,
/// which the core doesn't include.
enum class SliderAxis : std::uint8_t { kHorizontal, kVertical };

/// A slider's range, step and value, and the press on it that holds.
class SliderModel {
 public:
  /// The knob's length along the slider, in units (R19).
  static constexpr double kKnobLength = 16;

  /// A slider at `value` of `minimum` to `maximum`, with no step. Gives
  /// `kOutOfRange` when a number isn't finite, the minimum isn't below the
  /// maximum, or the value is outside them.
  [[nodiscard]] static std::expected<SliderModel, Error> Make(
      double minimum, double maximum, double value,
      SliderAxis axis = SliderAxis::kHorizontal);

  /// Sets the range; the value moves to the nearest allowed one. Gives
  /// `kOutOfRange`, and changes nothing, when a number isn't finite, the
  /// minimum isn't below the maximum, or the range is smaller than the step.
  [[nodiscard]] std::expected<void, Error> SetRange(double minimum,
                                                    double maximum);

  /// Sets the step, or removes it with none; the value moves to the nearest
  /// allowed one. Gives `kOutOfRange`, and changes nothing, for a step that
  /// isn't finite, isn't above 0, or is above the maximum less the minimum.
  [[nodiscard]] std::expected<void, Error> SetStep(std::optional<double> step);

  /// Sets the value, to the nearest allowed one. Gives `kOutOfRange`, and
  /// changes nothing, for a value outside the range or not finite.
  [[nodiscard]] std::expected<void, Error> SetValue(double value);

  /// Sets the form of the tick marks, or removes them with none or an empty
  /// list (R1). Gives `kOutOfRange`, and changes nothing, for what the form
  /// doesn't take (R2). The value moves to the nearest allowed one while the
  /// slider is locked before or after the call (R33).
  [[nodiscard]] std::expected<void, Error> SetMarks(
      std::optional<MarkForm> form);

  /// Locks the knob to the marks, or unlocks it; the value moves to the
  /// nearest allowed one (R31, R33).
  void SetLocked(bool locked);

  /// The mark values, or none while the marks are off.
  [[nodiscard]] std::optional<MarkValues> Marks() const;

  [[nodiscard]] double Value() const { return value_; }

  /// The value's share of the range, from 0 at the minimum to 1 at the
  /// maximum.
  [[nodiscard]] double Share() const;

  /// A left press at `place` units from the left edge of a slider `length`
  /// units long, `off_center` units across it from its middle line, where
  /// the knob's center is (R14). Says whether the value changed.
  [[nodiscard]] bool Press(double place, double length, double off_center);
  /// The pointer's move to `place` with the press held.
  [[nodiscard]] bool Drag(double place, double length);
  /// The press's end at `place`, which counts as a last drag.
  [[nodiscard]] bool Release(double place, double length);
  /// Drops the press and leaves the value (R18).
  void Cancel() { grab_.reset(); }

  /// A key pressed with no modifier held (R16): whether it changed the value,
  /// or none for a key that isn't the slider's.
  [[nodiscard]] std::optional<bool> Key(std::uint32_t keysym);

 private:
  // The place pressed and the value there: a drag back to it gives exactly
  // that value, so rounding never counts as a change (R13).
  struct Anchor {
    double place;
    double value;
  };

  SliderModel(double minimum, double maximum, double value, SliderAxis axis)
      : minimum_(minimum), maximum_(maximum), value_(value), axis_(axis) {}

  // `place`, from the left or top edge, as a distance from the minimum's end.
  [[nodiscard]] double FromMinimum(double place, double length) const;

  // The allowed value nearest to `number`.
  [[nodiscard]] double Nearest(double number) const;
  // The mark values while they are the allowed ones: the slider is locked and
  // there is one at least (R31).
  [[nodiscard]] std::optional<MarkValues> LockedMarks() const;
  // After a call to do with the marks, moves the value to an allowed one and
  // forgets the place pressed, if the slider was or is locked (R33).
  void SettleIfLocked(bool was_locked);
  // What `Key` does while the marks' values are the allowed ones, a page
  // being `tenth` of the range.
  [[nodiscard]] std::optional<bool> LockedKey(std::uint32_t keysym,
                                              const MarkValues &marks,
                                              double tenth);
  // Takes the value of a knob whose center is at `center`, and says whether
  // it changed.
  [[nodiscard]] bool MoveKnobTo(double center, double length);
  // Takes the allowed value nearest to `number`, one past an end stopping
  // there, and says whether the value changed.
  [[nodiscard]] bool MoveValueTo(double number);
  // Takes `value`, and says whether it changed.
  [[nodiscard]] bool Take(double value);

  double minimum_;
  double maximum_;
  double value_;
  std::optional<double> step_;
  // The marks' form while they are on, and whether the app asked to lock.
  std::optional<MarkForm> form_;
  bool lock_ = false;
  SliderAxis axis_;
  // While a press holds, how far it is from the knob's center.
  std::optional<double> grab_;
  std::optional<Anchor> anchor_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_SLIDER_MODEL_H_
