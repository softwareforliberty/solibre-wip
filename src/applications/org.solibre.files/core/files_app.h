// Which Files windows are open and which has the focus (desktop R53): the
// state of the `File` menu's Close Window item and its target. No widget. Pure.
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

class FilesApp {
 public:
  /// Makes room for a window, which opens with the focus, and gives its id.
  /// Files has no cap of its own: the display may refuse the window, which
  /// `Closed` then takes back.
  [[nodiscard]] WindowId Open();
  /// The window has the keyboard focus. A window that is not open is ignored.
  void Focused(WindowId window);
  /// The window is closed. A window that is not open is ignored.
  void Closed(WindowId window);

  [[nodiscard]] std::size_t Count() const { return recent_.size(); }
  /// Whether `Close Window` is enabled: Files has a window.
  [[nodiscard]] bool CanClose() const { return !recent_.empty(); }
  /// The window that `Close Window` closes: the one that last had the
  /// keyboard focus, if Files has a window.
  [[nodiscard]] std::optional<WindowId> CloseTarget() const;

 private:
  WindowId next_ = 1;
  // The open windows, the one that last had the focus first.
  std::vector<WindowId> recent_;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_CORE_FILES_APP_H_
