// A text field (toolkit-demo R27, R35, R51; files-app R37, R42, R44).
#ifndef SOLIBRE_TOOLKIT_TEXT_FIELD_H_
#define SOLIBRE_TOOLKIT_TEXT_FIELD_H_

#include <expected>
#include <functional>
#include <optional>
#include <string>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/widget.h>

namespace solibre::toolkit {

/// A line of text that the user edits, in the theme's field look.
class SOLIBRE_TOOLKIT_EXPORT TextField final : public Widget {
 public:
  /// An empty field.
  TextField();
  TextField(const TextField &) = delete;
  TextField &operator=(const TextField &) = delete;
  TextField(TextField &&) = delete;
  TextField &operator=(TextField &&) = delete;
  /// Takes the field out of its window.
  ~TextField() override;

  /// The field's text as it is now: the user's latest edit, or what the app
  /// last set.
  [[nodiscard]] const std::string &Text() const;
  /// Sets the field's text, which may not be longer than its maximum length
  /// in code points, nor 1,024 bytes.
  [[nodiscard]] std::expected<void, Error> SetText(std::string text);
  /// Sets the text drawn while the field is empty: at most 256 bytes. It is
  /// also the label assistive tools read.
  [[nodiscard]] std::expected<void, Error> SetPlaceholder(std::string text);
  /// Sets the most code points the field holds, 1 to 1,024. A maximum below
  /// the length of the text is refused.
  [[nodiscard]] std::expected<void, Error> SetMaxLength(int length);
  /// Sets whether the field takes input.
  [[nodiscard]] std::expected<void, Error> SetEnabled(bool enabled);
  /// Sets what runs, on the thread of the event loop, after each edit, given
  /// the field's text now. It gives nothing to let the edit stand, or the
  /// text the field is to hold instead. An amendment that would break a rule
  /// is dropped, and the edit stands.
  void OnEdited(
      std::function<std::optional<std::string>(const std::string &)> handler);
  /// Sets what runs, on the thread of the event loop, when the user presses
  /// Enter in the field.
  void OnSubmitted(std::function<void()> handler);
  /// Asks that the field take its window's keyboard focus, as a press on it
  /// does, at the end of the event loop's turn: at once while the window has
  /// keyboard focus, else when it next gains it, in place of its first field.
  /// The caret is after the text. The last `Focus` or `Window::ClearFocus` of
  /// a turn wins. A field in no window, disabled, or removed before the turn
  /// ends takes no focus, and nothing else changes.
  void Focus();
  /// Sets whether the field may take its window's focus as its first field,
  /// true by default. A window whose only fields say false gains keyboard
  /// focus with no focused control; Tab, a press and `Focus` still focus the
  /// field.
  void SetFirstFocus(bool first);
  /// Sets whether the field joins its window's undo stack (toolkit-parts
  /// R51), true by default: each of its undo steps is then a `Typing` step of
  /// the stack, and Super+Z in it acts as the active stack's Undo. A field
  /// kept out (false) undoes by itself, as before. The field joins only
  /// while its window has a stack (`Window::UndoStack`).
  void SetJoinsUndo(bool joins);
  /// Sets what runs, on the thread of the event loop, with true when the
  /// field takes its window's focused control and with false when it loses
  /// it, by any cause, the window's keyboard focus aside.
  void OnFocusChanged(std::function<void(bool)> handler);
  /// Whether the field has its window's focused control, as the latest
  /// `OnFocusChanged` call said: false before any.
  [[nodiscard]] bool HasFocus() const;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_TEXT_FIELD_H_
