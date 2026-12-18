// The demo's window (toolkit-demo R4, R58, R59): built from the toolkit's
// public classes alone, and wired to what the demo decides.
#ifndef SOLIBRE_DEMO_DEMO_WINDOW_H_
#define SOLIBRE_DEMO_DEMO_WINDOW_H_

#include <chrono>
#include <expected>
#include <functional>
#include <memory>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/window.h>

#include "core/demo_state.h"
#include "parts_page.h"

namespace solibre::demo {

class DemoWindow {
 public:
  /// What the freeze button does for its time: blocks the event loop, so a
  /// test can pass a function that only records the time.
  using Sleep = std::function<void(std::chrono::seconds)>;

  /// Makes the `Demo` window on `application`, which must be connected, and
  /// wires its parts: the count button, the echo, the digits field, the
  /// freeze button, the list's rows. The demo must outlive the application's
  /// loop, as the callbacks it sets use it. The rule that was broken when a
  /// call of the toolkit fails.
  [[nodiscard]] static std::expected<std::unique_ptr<DemoWindow>,
                                     toolkit::Error>
  Make(toolkit::Application &application, Sleep sleep);

  DemoWindow(const DemoWindow &) = delete;
  DemoWindow &operator=(const DemoWindow &) = delete;
  DemoWindow(DemoWindow &&) = delete;
  DemoWindow &operator=(DemoWindow &&) = delete;
  ~DemoWindow() = default;

 private:
  explicit DemoWindow(Sleep sleep) : sleep_(std::move(sleep)) {}

  [[nodiscard]] std::expected<void, toolkit::Error> Build(
      toolkit::Application &application);
  [[nodiscard]] std::expected<void, toolkit::Error> BuildBasics(
      toolkit::Column &root);
  // Sets the count to `to` and keeps a `Count` step of the window's undo stack
  // that sets it back; nothing changes when the stack can't hold the step.
  void ChangeCount(int to);

  DemoState state_;
  Sleep sleep_;
  toolkit::Window *window_ = nullptr;
  toolkit::Label *clicks_ = nullptr;
  std::unique_ptr<PartsPage> parts_;
};

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_DEMO_WINDOW_H_
