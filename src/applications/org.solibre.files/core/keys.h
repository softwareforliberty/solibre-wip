// The keys Files acts on itself (files-app R4, R6, R15 to R18, R24, R30, R41):
// the modifier keys it tracks, since a key carries no modifier state, and the
// command each key is while no field takes it. Pure.
#ifndef SOLIBRE_FILES_CORE_KEYS_H_
#define SOLIBRE_FILES_CORE_KEYS_H_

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

/// What a key is to a folder window.
enum class KeyCommand : std::uint8_t {
  kNone,         ///< Nothing of Files': the view or a field takes it.
  kRename,       ///< F2 or Enter (R4).
  kCloseField,   ///< Escape with a rename or Go to Folder field open (R6, R15).
  kClearFilter,  ///< Escape with the filter field focused (R30).
  kMoveToTrash,  ///< Super+BackSpace (R7, R41).
  kToggleHidden,  ///< Super+Shift+`.` (R24, R41).
  kBack,          ///< Super+Left (R18, R41).
  kForward,       ///< Super+Right (R18, R41).
  kFirst,         ///< Home (R17).
  kLast,          ///< End (R17).
  kPageUp,        ///< Page Up (R17).
  kPageDown,      ///< Page Down (R17).
  kTypeAhead      ///< A press with text (R16).
};

/// The command of a press of `keysym`, with `text` the text it types, while
/// `held` are the modifiers held, `open_field` says a rename or Go to Folder
/// field is open and `filter_focused` that the filter field has the focus. No
/// key is Files' own while a field takes it, but Escape.
[[nodiscard]] KeyCommand KeyCommandOf(std::uint32_t keysym,
                                      std::string_view text,
                                      const ModifierKeys &held, bool open_field,
                                      bool filter_focused);

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_CORE_KEYS_H_
