// A window (toolkit-demo R51, R54, R57).
#ifndef SOLIBRE_TOOLKIT_WINDOW_H_
#define SOLIBRE_TOOLKIT_WINDOW_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <concepts>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

namespace detail {
class CoreAccess;
class WindowNode;
}  // namespace detail

class Application;
class UndoStack;

/// A window on the display. The application that made it owns it, and
/// destroys it once it has closed: a reference to a window is not to be used
/// after the window closes.
class SOLIBRE_TOOLKIT_EXPORT Window final {
 public:
  Window(const Window &) = delete;
  Window &operator=(const Window &) = delete;
  Window(Window &&) = delete;
  Window &operator=(Window &&) = delete;
  /// Takes the window's widgets out of it.
  ~Window();

  /// Sets the window's content, which the window owns, in place of any it
  /// had, and gives a reference to it, or the rule that was broken. The
  /// content fills the window. It is destroyed when it fails.
  // jscpd:ignore-start (a constrained template, so it is declared in each class
  // that takes content)
  template <std::derived_from<Widget> W>
  [[nodiscard]] std::expected<std::reference_wrapper<W>, Error> SetContent(
      std::unique_ptr<W> content) {
    return detail::AsPlaced<W>(
        Place(std::unique_ptr<Widget>(std::move(content))));
  }
  // jscpd:ignore-end

  /// Sets the window's title, 1 to 128 bytes, in its title bar and the
  /// display's record; `kOutOfRange` for any other, which changes nothing.
  [[nodiscard]] std::expected<void, Error> SetTitle(std::string title);
  /// Asks the display to raise the window above every other normal window and
  /// focus it (text-editor R16). `Error::kOutOfRange` for a window that is
  /// not a normal one. The request goes with the turn's other changes.
  [[nodiscard]] std::expected<void, Error> Raise();
  /// Leaves the window with no focused control at the end of the event loop's
  /// turn, as a removed focused control does; a field it takes the focus from
  /// keeps its text and caret. It does nothing when no control is focused. The
  /// last of the turn's `ClearFocus` and `TextField::Focus` calls wins.
  void ClearFocus();
  /// Closes the window at the end of the event loop's turn, as its close
  /// button does, without asking `OnClose`.
  void Close();
  /// Sets what runs, on the thread of the event loop, when the user presses
  /// the window's close button. It gives whether the window is to close; with
  /// no handler the window closes.
  void OnClose(std::function<bool()> handler);
  /// The window's undo stack, made on first use (toolkit-parts R50, R51):
  /// the fields and areas of the window join it, and the ready-made Undo and
  /// Redo items act on it while the window has keyboard focus. It lasts as
  /// long as the window.
  [[nodiscard]] class UndoStack &UndoStack();
  /// Makes the window use `stack`, which another window or a document shares,
  /// in place of its own, which stays until the window goes. `stack` outlives
  /// the window.
  void SetUndoStack(class UndoStack &stack);
  /// Sets what runs, on the thread of the event loop, when the window's size
  /// changes, given the new size in logical units.
  void OnResized(std::function<void(Size)> handler);
  /// Sets what runs, on the thread of the event loop, for each key the
  /// desktop does not take (its Super shortcuts), while the window has
  /// keyboard focus.
  void OnKey(std::function<void(const Key &)> handler);
  /// Sets what runs, on the thread of the event loop, when the window gains
  /// or loses keyboard focus, which an open menu taking it from the window
  /// is too.
  void OnFocused(std::function<void(bool)> handler);

 private:
  friend class Application;
  friend class detail::CoreAccess;

  Window(Application &application, std::unique_ptr<detail::WindowNode> node);
  [[nodiscard]] std::expected<std::reference_wrapper<Widget>, Error> Place(
      std::unique_ptr<Widget> content);

  Application *application_;
  std::unique_ptr<detail::WindowNode> node_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_WINDOW_H_
