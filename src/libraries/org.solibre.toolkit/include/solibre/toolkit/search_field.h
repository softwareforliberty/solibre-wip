// A search field: a text field with a clear button (toolkit-parts R22).
#ifndef SOLIBRE_TOOLKIT_SEARCH_FIELD_H_
#define SOLIBRE_TOOLKIT_SEARCH_FIELD_H_

// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

class Box;
class TextField;

namespace detail {
class ClearRegion;
}  // namespace detail

/// A text field 160 units wide unless set, whose placeholder is `Search`
/// unless set, with a clear button at its end while it holds text. A click on
/// the button, and Escape while the field has focus, empty the field, each
/// telling `OnEdited` as an edit does, and Escape also calls `OnEscape`.
/// `OnEdited` is told only when the text changes, so Escape in an empty field
/// calls only `OnEscape`. The button takes no keyboard focus and is no stop of
/// Tab.
class SOLIBRE_TOOLKIT_EXPORT SearchField final : public Widget {
 public:
  /// An empty search field.
  SearchField();
  SearchField(const SearchField &) = delete;
  SearchField &operator=(const SearchField &) = delete;
  SearchField(SearchField &&) = delete;
  SearchField &operator=(SearchField &&) = delete;
  /// Takes the field out of its window.
  ~SearchField() override;

  /// The text the field holds, as `TextField::Text` gives it.
  [[nodiscard]] const std::string &Text() const;
  /// Sets the text as `TextField::SetText` does; the clear button follows.
  [[nodiscard]] std::expected<void, Error> SetText(std::string text);
  /// Sets the placeholder as `TextField::SetPlaceholder` does.
  [[nodiscard]] std::expected<void, Error> SetPlaceholder(std::string text);
  /// Sets the most code points as `TextField::SetMaxLength` does.
  [[nodiscard]] std::expected<void, Error> SetMaxLength(int length);
  /// Sets whether the field takes input, as `TextField::SetEnabled` does.
  [[nodiscard]] std::expected<void, Error> SetEnabled(bool enabled);
  /// Sets what runs after an edit, and after the clear button or Escape
  /// empties the field, as `TextField::OnEdited` does.
  void OnEdited(
      std::function<std::optional<std::string>(const std::string &)> handler);
  /// Sets what runs when Enter is pressed in the field, as
  /// `TextField::OnSubmitted` does.
  void OnSubmitted(std::function<void()> handler);
  /// Asks that the field take its window's keyboard focus, as
  /// `TextField::Focus` does.
  void Focus();
  /// Sets whether the field may take its window's first focus, as
  /// `TextField::SetFirstFocus` does.
  void SetFirstFocus(bool first);
  /// Sets whether the field joins its window's undo stack, as
  /// `TextField::SetJoinsUndo` does.
  void SetJoinsUndo(bool joins);
  /// Sets what runs when the field gains or loses focus, as
  /// `TextField::OnFocusChanged` does.
  void OnFocusChanged(std::function<void(bool)> handler);
  /// Whether the field has its window's focus, as `TextField::HasFocus` says.
  [[nodiscard]] bool HasFocus() const;

  /// Sets what runs, on the thread of the event loop, when Escape is pressed
  /// while the field has focus, after the field has been emptied.
  void OnEscape(std::function<void()> handler);

 private:
  // Empties the field and tells `OnEdited` when it held text.
  void ClearText();
  // Shows the clear button while the field holds text, and not otherwise.
  void ShowClearButton(bool wanted);

  std::function<std::optional<std::string>(const std::string &)> on_edited_;
  std::function<void()> on_escape_;
  std::unique_ptr<TextField> field_;
  std::unique_ptr<Box> clear_;
  detail::ClearRegion *region_ = nullptr;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_SEARCH_FIELD_H_
