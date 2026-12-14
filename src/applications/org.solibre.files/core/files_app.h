// Which Files windows are open, of which kind, and which has the focus (desktop
// R53; files-app R28, Definitions): the state of the `File` menu's Close
// Window item and its target, and the target window every other item acts on.
// No widget. Pure.
#ifndef SOLIBRE_FILES_CORE_FILES_APP_H_
#define SOLIBRE_FILES_CORE_FILES_APP_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace solibre::files {

/// A window of Files, named for as long as it is open. A number is never
/// given again.
using WindowId = std::uint32_t;

/// The three kinds of window Files has.
enum class WindowKind : std::uint8_t {
  kFolder,      ///< A folder window.
  kProperties,  ///< A Properties window, opened from a folder window.
  kEmptyTrash   ///< The Empty Trash window, opened from a folder window.
};

class FilesApp {
 public:
  /// Makes room for a folder window, which opens with the focus, and gives its
  /// id. Files has no cap of its own: the display may refuse the window, which
  /// `Closed` then takes back.
  [[nodiscard]] WindowId Open();
  /// Makes room for a Properties window opened from the folder window `from`,
  /// which opens with the focus, and gives its id; 0 when `from` is not an
  /// open folder window.
  [[nodiscard]] WindowId OpenProperties(WindowId from);
  /// As `OpenProperties`, for the Empty Trash window.
  [[nodiscard]] WindowId OpenEmptyTrash(WindowId from);
  /// The window has the keyboard focus. A window that is not open is ignored.
  void Focused(WindowId window);
  /// The window is closed. A window that is not open is ignored.
  void Closed(WindowId window);

  [[nodiscard]] std::size_t Count() const { return recent_.size(); }
  /// Whether `Close Window` is enabled: Files has a window.
  [[nodiscard]] bool CanClose() const { return !recent_.empty(); }
  /// The window that `Close Window` closes: the one that last had the
  /// keyboard focus, of any kind, if Files has a window.
  [[nodiscard]] std::optional<WindowId> CloseTarget() const;
  /// The target window: the folder window that last had the keyboard focus, or
  /// the one a focused Properties or Empty Trash window was opened from.
  [[nodiscard]] std::optional<WindowId> Target() const;
  /// The kind of an open window.
  [[nodiscard]] std::optional<WindowKind> KindOf(WindowId window) const;

 private:
  // An open window and, for one that isn't a folder window, the folder window
  // it was opened from.
  struct Window {
    WindowId id = 0;
    WindowKind kind = WindowKind::kFolder;
    WindowId from = 0;
  };

  [[nodiscard]] WindowId OpenFrom(WindowKind kind, WindowId from);
  [[nodiscard]] const Window *Find(WindowId window) const;

  WindowId next_ = 1;
  // The open windows, the one that last had the focus first.
  std::vector<Window> recent_;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_CORE_FILES_APP_H_
