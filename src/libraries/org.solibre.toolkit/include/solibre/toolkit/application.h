// The application: the connection to the display, the event loop and the
// windows (toolkit-demo R52 to R57).
#ifndef SOLIBRE_TOOLKIT_APPLICATION_H_
#define SOLIBRE_TOOLKIT_APPLICATION_H_

// jscpd:ignore-start (each header names what it uses)
#include <chrono>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include <solibre/toolkit/descriptor_watch.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/owned_fd.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

namespace solibre::undo {
class UndoStack;
}  // namespace solibre::undo

namespace solibre::toolkit {

class Menu;

namespace detail {
class Connector;
class CoreAccess;
class Platform;
struct WindowSpec;
}  // namespace detail

/// An app's connection to the display, its event loop and its windows. Every
/// call but `Post` is made on the thread that calls `Run`; callbacks run there
/// too.
class SOLIBRE_TOOLKIT_EXPORT Application {
 public:
  /// An application that is not connected yet.
  Application();
  Application(const Application &) = delete;
  Application &operator=(const Application &) = delete;
  Application(Application &&) = delete;
  Application &operator=(Application &&) = delete;
  /// Destroys the windows, which closes the connection.
  ~Application();

  /// Connects to the display, and returns once its first `environment` has
  /// come, so `Scale` is known. `Error::kNotConnected` when the display is not
  /// there or ends first, and `Error::kAlreadyConnected` on a second call,
  /// which changes nothing.
  [[nodiscard]] std::expected<void, Error> Connect();

  /// Runs the event loop until it ends, and gives the status for the process
  /// to exit with: the code `Quit` was given, which the desktop's quit gives
  /// as 0 once every window is closed, and 1 when the connection fails or
  /// ends. The last window closing does not end it: the app runs until it
  /// quits. Gives 1 at once when the application is not connected.
  [[nodiscard]] int Run();

  /// Sets what runs when the desktop quits the app: it gives whether the app
  /// is to quit. With no handler, or when it gives true, every window closes
  /// and `Run` gives 0; when it gives false, nothing happens.
  void OnQuit(std::function<bool()> handler);
  /// Sets what runs when the desktop asks for a window again, after the app's
  /// last one closed. With no handler, nothing happens.
  void OnReopen(std::function<void()> handler);
  /// Sets what runs for the app's Settings menu item, and tells the desktop
  /// the app has one; with no handler the item is disabled.
  void OnSettings(std::function<void()> handler);
  /// Sets what runs, in place of the toolkit's About window, when the user
  /// picks the app's `About <name>` item (toolkit-parts R32); it runs on the
  /// thread of `Run`. With none, the window opens.
  void OnAbout(std::function<void()> handler);
  /// Sets the values the About window shows in place of the manifest's, each
  /// that `options` sets. `Error::kOutOfRange`, changing nothing, for a value
  /// outside the manifest's range for it (R31).
  [[nodiscard]] std::expected<void, Error> SetAboutOptions(
      AboutOptions options);
  /// Shows the About window (R33), or raises and focuses it when it is open:
  /// at most one is open. `Error::kNotConnected` before `Connect`, and the
  /// error a window would give for the window it makes.
  [[nodiscard]] std::expected<void, Error> ShowAbout();

  /// The screen's scale: 1 is one device pixel to a unit, 1 before the first
  /// `environment`.
  [[nodiscard]] double Scale() const;
  /// The screen's size in units, from the latest `environment`.
  [[nodiscard]] Size ScreenSize() const;
  /// The path of the bundle folder whose start made the connection, from the
  /// latest `environment`; none when none did.
  [[nodiscard]] std::optional<std::string> BundleFolder() const;
  /// The app's id, such as `org.solibre.text-editor`: the `id` the latest
  /// `environment` gives from its manifest (ADR 0023); none when none did, or
  /// when it has no id.
  [[nodiscard]] std::optional<std::string> AppId() const;
  /// Whether the app was started to open a document: the latest
  /// `environment`'s `opening` (text-editor R14), which is true when an `open`
  /// waits for the start.
  [[nodiscard]] bool StartedToOpen() const;
  /// Sets what runs, on the thread of `Run`, for each document the display
  /// asks the app to open, given its path (text-editor R14). The `open`s that
  /// came before a handler was set, at most 8 in the order they came, are
  /// given to it at once; a ninth was dropped.
  void OnOpen(std::function<void(const std::string &path)> handler);
  /// Asks the display to open the document at `path` in the app that opens
  /// such documents, which starts it if it is stopped. `Error::kPathInvalid`
  /// for a path that is not absolute, or is empty or over 4,095 bytes, and
  /// `Error::kNotConnected` before `Connect`; nothing is sent then.
  [[nodiscard]] std::expected<void, Error> OpenDocument(
      const std::string &path);
  /// Sets what runs, on the thread of `Run`, at each `environment` that comes
  /// once it is set.
  void OnEnvironment(std::function<void(const Environment &)> handler);
  /// The variant the screen is in, from the latest `variant`: `Variant::kLight`
  /// before any, and always on a connection without the theme right, which is
  /// sent none (system-settings R15). `Connect` returns knowing it.
  [[nodiscard]] Variant CurrentVariant() const;
  /// Sets what runs, on the thread of `Run`, at each `variant` that comes
  /// once it is set, given the variant.
  void OnVariant(std::function<void(Variant)> handler);
  /// Asks the display to switch the whole screen to `variant`, sent with the
  /// turn's other changes. `Error::kNotPermitted` on a connection whose
  /// `environment` says it has no theme right, `Error::kNotConnected` before
  /// `Connect`, and `Error::kTooManyChanges` when the transaction is full;
  /// nothing is sent then.
  [[nodiscard]] std::expected<void, Error> SetVariant(Variant variant);

  /// Why `Run` gave 1 because the connection failed, in a line to print: what
  /// could not be read, sent or decoded. Empty before `Run` ends, when the
  /// connection ended in order, and when the application is not connected.
  /// The library prints nothing itself.
  [[nodiscard]] std::string LastFailure() const;

  /// Adds a further menu after the others, which the application owns until
  /// `Menu::Remove`, and gives a reference to it. The menus are sent at the
  /// next transaction, and again to a new worker (R49, R50). At most 8, with
  /// a title of 1 to 64 bytes of display text: `Error::kTooManyMenus` or
  /// `Error::kMenuTitleInvalid` otherwise, changing nothing.
  [[nodiscard]] std::expected<std::reference_wrapper<Menu>, Error> AddMenu(
      std::string title);

  /// The application's own undo stack, made on first use (toolkit-parts
  /// R50): the stack of the ready-made Undo and Redo items when no window
  /// with a stack has had keyboard focus. It lasts as long as the
  /// application.
  [[nodiscard]] undo::UndoStack &UndoStack();

  /// Closes every window and ends `Run` with `code` once the turn in which it
  /// was called ends. The first code stands.
  void Quit(int code);

  /// Runs `function` on the thread of `Run`, after the messages of its turn
  /// and in the order posted. Callable from any thread once connected.
  void Post(std::function<void()> function);

  /// Calls `on_readable` on the thread of `Run`, once in each turn of the
  /// event loop in which `descriptor` is readable, at end of file, hung up or
  /// in error, until the watch given is destroyed, which a handler may do. It
  /// adds no timer: an idle app wakes only when a watched descriptor becomes
  /// ready. `descriptor` must outlive the watch. `Error::kOutOfRange` for a
  /// descriptor that is not open or is watched already, `Error::kLimit` for a
  /// 65th watch, and `Error::kNotConnected` before `Connect`; nothing is
  /// watched then.
  [[nodiscard]] std::expected<DescriptorWatch, Error> Watch(
      const OwnedFd &descriptor, std::function<void()> on_readable);

  /// As above for a descriptor that something else owns, such as a config
  /// library's: `descriptor` stays open, and its owner closes it, after the
  /// watch is destroyed (ADR 0028).
  [[nodiscard]] std::expected<DescriptorWatch, Error> Watch(
      int descriptor, std::function<void()> on_readable);

  /// Runs `function` on the thread of `Run` once `delay` has passed.
  void After(std::chrono::milliseconds delay, std::function<void()> function);

  /// Makes a window, which the application owns, and gives a reference to it.
  /// The title is 1 to 128 bytes; the sizes are in logical units, and the
  /// options' minimum is from 64 up to the size. `Error::kNotConnected` before
  /// `Connect`.
  [[nodiscard]] std::expected<std::reference_wrapper<Window>, Error>
  CreateWindow(std::string title, Size size, WindowOptions options = {});

  /// Makes a panel window (toolkit-parts R11), which the application owns, as
  /// `CreateWindow` does. It is shown above every normal window, its app's and
  /// others', while the app is the focused app, and Escape or its close button
  /// closes it. It closes when `owner`, a normal window of the app that was
  /// made in an earlier turn, does; with no owner it closes only by itself or
  /// by `Close`. `Error::kOutOfRange` for an owner that is not such a window,
  /// and for any panel window on the desktop's connection; nothing is sent
  /// then.
  [[nodiscard]] std::expected<std::reference_wrapper<Window>, Error>
  CreatePanelWindow(std::optional<std::reference_wrapper<Window>> owner,
                    std::string title, Size size, WindowOptions options = {});

 private:
  friend class detail::CoreAccess;
  friend class detail::Connector;

  struct Impl;

  // Whether `window` is one of this application's normal windows whose
  // creation was sent in an earlier turn, so the display holds it.
  [[nodiscard]] bool OwnsShownNormalWindow(const Window &window) const;

  // Makes a window of any kind from a spec, as `CreateWindow` and the
  // desktop's calls do, after the rules of a new window.
  [[nodiscard]] std::expected<std::reference_wrapper<Window>, Error> MakeWindow(
      detail::WindowSpec spec);
  [[nodiscard]] std::expected<void, Error> Attach(
      std::unique_ptr<detail::Platform> platform);
  // `Attach`, then the wait for the first `environment` that `Connect` makes.
  [[nodiscard]] std::expected<void, Error> AttachAndAwait(
      std::unique_ptr<detail::Platform> platform);

  std::unique_ptr<Impl> impl_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_APPLICATION_H_
