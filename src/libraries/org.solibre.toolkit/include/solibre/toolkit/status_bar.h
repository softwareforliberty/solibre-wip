// A status bar: a line of text along a window's bottom edge (toolkit-parts
// R20).
#ifndef SOLIBRE_TOOLKIT_STATUS_BAR_H_
#define SOLIBRE_TOOLKIT_STATUS_BAR_H_

// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <chrono>
#include <expected>
#include <memory>
#include <optional>
#include <string>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

namespace detail {
class EdgeLine;
}  // namespace detail

class Application;
class Label;
class Row;

/// A row 24 high holding one line of text, in `font.body` and
/// `text.secondary`, ending in an ellipsis when it is wider than the bar. Its
/// edge line, a separator along its top, is off until asked for.
class SOLIBRE_TOOLKIT_EXPORT StatusBar final : public Widget {
 public:
  /// An empty status bar, whose messages' durations `application`'s clock
  /// counts. `application` outlives it.
  explicit StatusBar(Application &application);
  StatusBar(const StatusBar &) = delete;
  StatusBar &operator=(const StatusBar &) = delete;
  StatusBar(StatusBar &&) = delete;
  StatusBar &operator=(StatusBar &&) = delete;
  /// Takes the bar out of its window.
  ~StatusBar() override;

  /// Sets the text the bar shows when no message does: at most 4,096 bytes.
  [[nodiscard]] std::expected<void, Error> SetText(std::string text);
  /// Shows `text` in the text's place until `ClearMessage`, a later
  /// `ShowMessage`, or `duration` ends, which is 0.1 to 3,600 seconds;
  /// the text set meanwhile shows once the message goes.
  /// `Error::kOutOfRange` for a duration outside that range, showing nothing
  /// new.
  [[nodiscard]] std::expected<void, Error> ShowMessage(
      std::string text,
      std::optional<std::chrono::milliseconds> duration = std::nullopt);
  /// Ends the message the bar shows, if it shows one.
  void ClearMessage();
  /// Sets whether the bar has its edge line.
  [[nodiscard]] std::expected<void, Error> SetEdgeLine(bool on);

 private:
  struct State;

  std::shared_ptr<State> state_;
  std::unique_ptr<Row> row_;
  std::unique_ptr<Label> text_;
  std::unique_ptr<detail::EdgeLine> edge_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_STATUS_BAR_H_
