// A text area: a field of many lines, whose text lives in the display's
// scene worker (text-editor R4, R10, R12).
#ifndef SOLIBRE_TOOLKIT_TEXT_AREA_H_
#define SOLIBRE_TOOLKIT_TEXT_AREA_H_

// jscpd:ignore-start (each header names what it uses)
#include <cstddef>
#include <expected>
#include <functional>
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
  /// Sets whether the area joins its window's undo stack (toolkit-parts
  /// R51), true by default, as `TextField::SetJoinsUndo` says.
  void SetJoinsUndo(bool joins);
  /// Sets the space kept round the text, on every side.
  [[nodiscard]] std::expected<void, Error> SetPadding(const Metric &all);
  /// Sets what runs, on the thread of the event loop, once for each edit the
  /// worker made to the text, after `Text()` follows it: the bytes
  /// `[start, end)` of the text before the edit were replaced by `inserted`.
  void OnEdited(std::function<void(std::size_t start, std::size_t end,
                                   const AreaText &inserted)>
                    handler);
  /// Where the caret is, as of the worker's last report; before one, line 1,
  /// column 1, nothing selected and the lines the text has. Columns and the
  /// selection count code points, not grapheme clusters.
  [[nodiscard]] TextAreaCaret Caret() const;
  /// Sets what runs, on the thread of the event loop, when the caret report
  /// differs from the one before: at most once for each frame the worker
  /// draws.
  void OnCaretChanged(std::function<void(const TextAreaCaret &)> handler);
  /// Sets what runs, on the thread of the event loop, when the worker refuses
  /// a text `SetText` gave, which leaves `Text()` as it was, or an edit the
  /// text was changed by, which puts `Text()` back on the text before it:
  /// `kNoMemory`, when the worker could not hold the text.
  void OnRefused(std::function<void(AreaRefusal reason)> handler);
  /// Sets what runs, on the thread of the event loop, when the worker holds a
  /// text `SetText` gave (it answered `area-set`): `Text()` is then that text,
  /// and every edit the worker reports after is an edit of it. Never for a
  /// refused set. Neither this nor `OnRefused` hears the answer to a set
  /// that a newer one waits behind: the newer set's answer is heard in its
  /// turn.
  void OnHeld(std::function<void()> handler);

 private:
  Application *application_;
  // The text handle last given, which `Text()` renews when the copy changed.
  mutable AreaText text_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_TEXT_AREA_H_
