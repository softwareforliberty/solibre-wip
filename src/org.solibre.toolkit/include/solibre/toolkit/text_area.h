// A text area: a field of many lines, whose text lives in the display's
// scene worker (text-editor R4, R10, R12).
#ifndef SOLIBRE_TOOLKIT_TEXT_AREA_H_
#define SOLIBRE_TOOLKIT_TEXT_AREA_H_

// jscpd:ignore-start (each header names what it uses)
#include <expected>
#include <string>
#include <string_view>

#include <solibre/toolkit/area_text.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

class Application;

/// A text of any size that the user edits over many lines, clipped to the
/// area and scrolled by it, in the theme's text area look. The worker edits
/// the text; the toolkit keeps a copy of it that follows each edit.
class SOLIBRE_TOOLKIT_EXPORT TextArea final : public Widget {
 public:
  /// An empty text area, which seals the text it is set through the
  /// `application`, which must outlive it and be connected before `SetText`.
  explicit TextArea(Application &application);
  TextArea(const TextArea &) = delete;
  TextArea &operator=(const TextArea &) = delete;
  TextArea(TextArea &&) = delete;
  TextArea &operator=(TextArea &&) = delete;
  /// Takes the text area out of its window.
  ~TextArea() override;

  /// Sets the area's text to `text`, replacing the caret, the selection and
  /// the undo steps; it takes effect when the worker answers, and gives the
  /// text `Text()` becomes then. The text is checked once and copied into
  /// sealed memory, and one set is outstanding at a time, the newest waiting.
  /// `Error::kTextInvalid` for bytes that are not text (valid UTF-8 with no
  /// NUL), `Error::kNoMemory` for a text the toolkit cannot hold, and
  /// `Error::kNotConnected` before the application is connected; nothing is
  /// sent then.
  [[nodiscard]] std::expected<AreaText, Error> SetText(std::string_view text);
  /// The text as the toolkit's copy has it: the worker's text as of the last
  /// `area-edited` or set it answered, which the worker may be ahead of.
  [[nodiscard]] const AreaText &Text() const;
  /// Sets the font: a font role of the theme, such as `font.mono`.
  [[nodiscard]] std::expected<void, Error> SetFont(const std::string &font);
  /// Sets the colour of the text: a role or token of the theme, or `#rrggbb`.
  [[nodiscard]] std::expected<void, Error> SetColour(const std::string &colour);
  /// Sets whether the area takes input.
  [[nodiscard]] std::expected<void, Error> SetEnabled(bool enabled);
  /// Sets the space kept round the text, on every side.
  [[nodiscard]] std::expected<void, Error> SetPadding(const Metric &all);

 private:
  Application *application_;
  // The text handle last given, which `Text()` renews when the copy changed.
  mutable AreaText text_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_TEXT_AREA_H_
