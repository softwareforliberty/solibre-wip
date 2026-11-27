// The application: the connection to the display, the event loop and the
// windows (toolkit-demo R52 to R57).
#ifndef SOLIBRE_TOOLKIT_APPLICATION_H_
#define SOLIBRE_TOOLKIT_APPLICATION_H_

// jscpd:ignore-start (each header names what it uses)
#include <chrono>
#include <expected>
#include <functional>
#include <memory>
#include <string>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

namespace solibre::toolkit {

namespace detail {
class Connector;
class PixelSealer;
class Platform;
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

  /// Connects to the display. `Error::kNotConnected` when the display is not
  /// there, and `Error::kAlreadyConnected` on a second call, which changes
  /// nothing.
  [[nodiscard]] std::expected<void, Error> Connect();

  /// Runs the event loop until it ends, and gives the status for the process
  /// to exit with: 0 once the last window has gone, 1 when the connection
  /// fails or ends, and the code `Quit` was given. Gives 1 at once when the
  /// application is not connected.
  [[nodiscard]] int Run();

  /// Why `Run` gave 1 because the connection failed, in a line to print: what
  /// could not be read, sent or decoded. Empty before `Run` ends, when the
  /// connection ended in order, and when the application is not connected.
  /// The library prints nothing itself.
  [[nodiscard]] std::string LastFailure() const;

  /// Ends `Run` with `code` once the turn in which it was called ends. The
  /// first code stands.
  void Quit(int code);

  /// Runs `function` on the thread of `Run`, after the messages of its turn
  /// and in the order posted. Callable from any thread once connected.
  void Post(std::function<void()> function);

  /// Runs `function` on the thread of `Run` once `delay` has passed.
  void After(std::chrono::milliseconds delay, std::function<void()> function);

  /// Makes a window, which the application owns, and gives a reference to it.
  /// The title is 1 to 128 bytes; the sizes are in logical units, and the
  /// minimum is from 64 up to the size. `Error::kNotConnected` before
  /// `Connect`.
  [[nodiscard]] std::expected<std::reference_wrapper<Window>, Error>
  CreateWindow(std::string title, Size size, Size minimum, bool resizable);

 private:
  friend class Image;
  friend class detail::Connector;

  struct Impl;

  [[nodiscard]] std::expected<void, Error> Attach(
      std::unique_ptr<detail::Platform> platform);
  [[nodiscard]] detail::PixelSealer *Sealer() const;

  std::unique_ptr<Impl> impl_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_APPLICATION_H_
