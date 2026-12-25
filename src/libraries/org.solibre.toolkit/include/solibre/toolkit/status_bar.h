// A status bar: a short text over a window's bottom corner, or a full-width
// row along its bottom edge (toolkit-parts R20, toolkit-polish R26 to R33).
#ifndef SOLIBRE_TOOLKIT_STATUS_BAR_H_
#define SOLIBRE_TOOLKIT_STATUS_BAR_H_

// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <chrono>
#include <concepts>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

namespace detail {
class EdgeLine;
}  // namespace detail

class Application;
class Label;

/// The two fixed heights of a full-width status bar, as Apple's window bottom
/// bars have: small is 22 units, large 32.
enum class StatusBarSize { kSmall, kLarge };

/// How a status bar looks and what it holds, chosen when it is made.
class SOLIBRE_TOOLKIT_EXPORT StatusBarStyle final {
 public:
  /// The short style: one text over the bottom leading corner of the widget
  /// the bar is placed in. It is always small.
  [[nodiscard]] static StatusBarStyle Short() {
    return {false, StatusBarSize::kSmall};
  }
  /// The full-width style, the default: a row the app fills with widgets,
  /// along the bottom of the widget the bar ends, `size` high.
  [[nodiscard]] static StatusBarStyle FullWidth(
      StatusBarSize size = StatusBarSize::kSmall) {
    return {true, size};
  }

  /// Whether the style is the full-width one.
  [[nodiscard]] bool IsFullWidth() const { return full_width_; }
  /// The size: small for a short bar.
  [[nodiscard]] StatusBarSize Size() const { return size_; }

 private:
  StatusBarStyle(bool full_width, StatusBarSize size)
      : full_width_(full_width), size_(size) {}

  bool full_width_;
  StatusBarSize size_;
};

/// A status bar, short or full-width as its style says, never both; made with
/// no style it is full-width and small.
///
/// A short bar sizes to its text up to half the width of the widget it is
/// placed in, is drawn over that widget's bottom leading corner and takes no
/// room; it is hidden while it has no text and no message. A full-width bar
/// is a row, 22 or 32 units high, which the app fills with any widgets as it
/// fills a `Toolbar`; it has an edge line, a separator along its top, until
/// `SetEdgeLine(false)`. Text and messages are in `font.body` and
/// `text.secondary`, one line ending in an ellipsis.
class SOLIBRE_TOOLKIT_EXPORT StatusBar final : public Widget {
 public:
  /// An empty status bar of `style`, whose messages' durations
  /// `application`'s clock counts. `application` outlives it.
  explicit StatusBar(Application &application,
                     StatusBarStyle style = StatusBarStyle::FullWidth());
  StatusBar(const StatusBar &) = delete;
  StatusBar &operator=(const StatusBar &) = delete;
  StatusBar(StatusBar &&) = delete;
  StatusBar &operator=(StatusBar &&) = delete;
  /// Takes the bar out of its window, with its widgets.
  ~StatusBar() override;

  /// The style the bar was made with.
  [[nodiscard]] StatusBarStyle Style() const { return style_; }

  /// Adds `child` after the others, and gives a reference to it, or the rule
  /// that was broken, as `Toolbar::Add` does. `Error::kOutOfRange` for a
  /// short bar, which holds no widgets, changing nothing.
  template <std::derived_from<Widget> W>
  [[nodiscard]] std::expected<std::reference_wrapper<W>, Error> Add(
      std::unique_ptr<W> child) {
    if (!style_.IsFullWidth()) {
      return std::unexpected(Error::kOutOfRange);
    }
    return row_->Add(std::move(child));
  }
  /// Adds `child` before `before`, one of the bar's widgets, as
  /// `Toolbar::Insert` does; `Error::kOutOfRange` for a short bar.
  template <std::derived_from<Widget> W>
  [[nodiscard]] std::expected<std::reference_wrapper<W>, Error> Insert(
      const Widget &before, std::unique_ptr<W> child) {
    if (!style_.IsFullWidth()) {
      return std::unexpected(Error::kOutOfRange);
    }
    return row_->Insert(before, std::move(child));
  }
  /// Takes `child` out of the bar and gives it back, or `Error::kOutOfRange`
  /// when it is not one of its widgets.
  template <std::derived_from<Widget> W>
  [[nodiscard]] std::expected<std::unique_ptr<W>, Error> Remove(W &child) {
    return row_->Remove(child);
  }
  /// Removes every widget and destroys them.
  void Clear();

  /// Sets the text a short bar shows when no message does: at most 4,096
  /// bytes. `Error::kOutOfRange` for a full-width bar, which shows text with
  /// a `Label` the app adds.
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
  /// Sets whether the bar has its edge line. `Error::kOutOfRange` for a
  /// short bar, whose border is fixed.
  [[nodiscard]] std::expected<void, Error> SetEdgeLine(bool on);
  /// Sets whether the bar is shown, which it is until the app turns it off.
  /// While off the bar is not drawn, takes no room and its widgets take no
  /// input; a message running meanwhile goes on, and shows again with the
  /// bar.
  void SetShown(bool shown);
  /// Whether the shown setting is on.
  [[nodiscard]] bool IsShown() const;

 private:
  struct State;

  StatusBarStyle style_;
  std::shared_ptr<State> state_;
  std::unique_ptr<Row> row_;
  std::unique_ptr<Row> message_row_;
  std::unique_ptr<Label> text_;
  std::unique_ptr<detail::EdgeLine> edge_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_STATUS_BAR_H_
