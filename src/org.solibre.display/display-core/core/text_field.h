// The typed text of the scene's field: R23's printable rule, the 64 code
// point limit and BackSpace over UTF-8. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_TEXT_FIELD_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_TEXT_FIELD_H_

#include <cstddef>
#include <string>
#include <string_view>

namespace solibre::display {

class TextField {
 public:
  static constexpr std::size_t kMaxCodePoints = 64;

  /// Appends `text` when every code point of it is printable (none below
  /// U+0020, none from U+007F to U+009F) and it is UTF-8, dropping what
  /// passes the limit. Gives whether the field changed.
  bool Append(std::string_view text);

  /// Removes the last code point. Gives whether the field changed.
  bool Backspace();

  [[nodiscard]] const std::string &Text() const { return text_; }

 private:
  std::string text_;
  std::size_t code_points_ = 0;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_TEXT_FIELD_H_
