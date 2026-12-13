// A text field (toolkit-demo R27, R35, R51).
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
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_TEXT_FIELD_H_
