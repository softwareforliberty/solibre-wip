// A number in a text field with an up and a down button (basic-widgets R20 to
// R29).
#ifndef SOLIBRE_TOOLKIT_NUMBER_FIELD_H_
#define SOLIBRE_TOOLKIT_NUMBER_FIELD_H_

// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <expected>
#include <functional>
#include <memory>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

/// The numbers a number field takes.
struct NumberFieldRange {
  /// The least and the greatest value: finite, within 1,000,000,000 of 0, and
  /// the least not above the greatest once rounded to the places.
  double least = 0;
  /// The greatest value, 100 unless set (R20).
  // NOLINTNEXTLINE(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
  double greatest = 100;
  /// What one step adds or takes away: finite, at most 1,000,000,000 and
  /// above 0 once rounded to the places.
  double step = 1;
  /// The decimal places the number field shows, 0 to 6.
  int places = 0;
};

/// A number in a text field with an up and a down button at its end, 120 units
/// wide unless set and 36 high. The app sets the range and reads and sets the
/// value, 0 of 0 to 100 by steps of 1 with no places when made. The field is
/// the widget's one Tab stop, and the widget a linked label and `SetLabel`
/// name. Its typed text stays out of the window's undo stack.
class SOLIBRE_TOOLKIT_EXPORT NumberField final : public Widget {
 public:
  /// A number field at 0.
  NumberField();
  NumberField(const NumberField &) = delete;
  NumberField &operator=(const NumberField &) = delete;
  NumberField(NumberField &&) = delete;
  NumberField &operator=(NumberField &&) = delete;
  /// Takes the number field out of its window.
  ~NumberField() override;

  /// Sets the least and greatest value, the step and the places. The value is
  /// rounded to the new places, then moved to the nearest limit when outside,
  /// and any typed text is replaced. `Error::kOutOfRange`, changing nothing,
  /// for a range that breaks a rule of `NumberFieldRange`.
  [[nodiscard]] std::expected<void, Error> SetRange(
      const NumberFieldRange &range);
  /// Sets the value, rounded to the places, replacing any typed text.
  /// `Error::kOutOfRange`, changing nothing, for one that is not finite or is
  /// outside the range once rounded.
  [[nodiscard]] std::expected<void, Error> SetValue(double value);
  /// The value, or what a commit of the typed text would make it, committing
  /// nothing.
  [[nodiscard]] double Value() const;
  /// Sets what runs, on the thread of the event loop, with the new value after
  /// Enter, the field losing focus, or a click or key that steps leaves a value
  /// different from the last one committed; the app setting the value or the
  /// range calls nothing. The handler may set the value or destroy the
  /// number field.
  void OnChanged(std::function<void(double)> handler);
  /// Asks that the field take its window's keyboard focus, as
  /// `TextField::Focus` does.
  void Focus();
  /// Sets whether the field may take its window's first focus, as
  /// `TextField::SetFirstFocus` does; true by default.
  void SetFirstFocus(bool first);

 private:
  // The model, the field and the buttons.
  struct State;

  std::unique_ptr<State> state_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_NUMBER_FIELD_H_
