// A progress bar, indeterminate or with a value (toolkit-demo R44, R51;
// basic-widgets R5 to R7).
#ifndef SOLIBRE_TOOLKIT_PROGRESS_BAR_H_
#define SOLIBRE_TOOLKIT_PROGRESS_BAR_H_

#include <expected>
#include <memory>
#include <optional>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/widget.h>

namespace solibre::toolkit {

class Box;

/// A track with a bar. Without a value the bar runs along the track and back
/// by itself, which the scene worker animates, so it keeps moving while the
/// app is busy; with one it fills the track from the leading edge.
class SOLIBRE_TOOLKIT_EXPORT ProgressBar final : public Widget {
 public:
  /// A progress bar with no value, which is as wide as its parent gives it.
  ProgressBar();
  ProgressBar(const ProgressBar &) = delete;
  ProgressBar &operator=(const ProgressBar &) = delete;
  ProgressBar(ProgressBar &&) = delete;
  ProgressBar &operator=(ProgressBar &&) = delete;
  /// Takes the progress bar out of its window.
  ~ProgressBar() override;

  /// Sets the value, from 0 to 1, which the bar fills the track to, to the
  /// nearest thousandth; none sets the bar running again. A value below 0,
  /// above 1 or NaN is refused.
  [[nodiscard]] std::expected<void, Error> SetValue(
      std::optional<double> value);
  /// The value, none when the bar is indeterminate, as it is when made.
  [[nodiscard]] std::optional<double> Value() const;
  /// Shows the value as a percentage after the track, or takes it away, as it
  /// is when made. With no value the label is empty and keeps its room.
  [[nodiscard]] std::expected<void, Error> SetPercentageShown(bool shown);
  /// Sets the decimal places of the percentage, 0 to 3, 0 when made; they are
  /// kept while the label is off.
  [[nodiscard]] std::expected<void, Error> SetPercentagePlaces(int places);

 private:
  struct State;

  std::unique_ptr<Box> bar_;
  std::unique_ptr<State> state_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_PROGRESS_BAR_H_
