// The keys that move a folder list's selection (files-app R16, R17, R41; Text
// Editor's Open window, R31), and the modifier keys tracked to tell them from
// shortcuts. Pure.
#ifndef SOLIBRE_FILES_BROWSE_CORE_LIST_KEYS_H_
#define SOLIBRE_FILES_BROWSE_CORE_LIST_KEYS_H_

#include <cstdint>
#include <string_view>

namespace solibre::files {

/// Which of Super, Shift, Alt and Ctrl are held, from their presses and
/// releases in one window (R41).
class ModifierKeys {
 public:
  /// A key is pressed; a key that is no modifier is ignored.
  void Press(std::uint32_t keysym);
  /// A key is released; a modifier that was not pressed is ignored.
  void Release(std::uint32_t keysym);
  /// The window lost the keyboard focus: nothing is held.
  void Forget();

  [[nodiscard]] bool Super() const { return super_ > 0; }
  [[nodiscard]] bool Shift() const { return shift_ > 0; }
  [[nodiscard]] bool Alt() const { return alt_ > 0; }
  [[nodiscard]] bool Ctrl() const { return ctrl_ > 0; }

 private:
  // Each modifier has a key on each side, so each counts the keys held.
  void Change(std::uint32_t keysym, int by);

  int super_ = 0;
  int shift_ = 0;
  int alt_ = 0;
  int ctrl_ = 0;
};

/// What a key does to a folder list.
enum class ListKey : std::uint8_t {
  kNone,
  kFirst,     ///< Home (R17).
  kLast,      ///< End (R17).
  kPageUp,    ///< Page Up (R17).
  kPageDown,  ///< Page Down (R17).
  kTypeAhead  ///< A press with text, no Super, Alt or Ctrl held (R16).
};

/// What a press of `keysym`, with `text` the text it types and `held` the
/// modifiers held, does to the list: Home, End and the pages with no Super,
/// Alt or Ctrl held, and type-ahead for text that isn't a control character's.
[[nodiscard]] ListKey ListKeyOf(std::uint32_t keysym, std::string_view text,
                                const ModifierKeys &held);

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_BROWSE_CORE_LIST_KEYS_H_
