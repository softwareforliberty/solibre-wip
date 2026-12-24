// What the demo's pages share (toolkit-showcase R29 to R33): the application,
// the window, the demo's state and the long-lived objects their buttons use.
#ifndef SOLIBRE_DEMO_PAGES_PAGE_HOST_H_
#define SOLIBRE_DEMO_PAGES_PAGE_HOST_H_

#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/file_chooser.h>
#include <solibre/toolkit/pop_up_menu.h>
#include <solibre/toolkit/stack_sidebar.h>
#include <solibre/toolkit/window.h>

#include "core/demo_state.h"

namespace solibre::demo {

/// What the pages share. Each callback a page sets holds it, so it lives as
/// long as the pages do, and the demo's window closing does not leave a page
/// a state that is gone: `IsOpen` says whether the window still is.
class PageHost {
 public:
  /// What the freeze button does for its time.
  using Sleep = std::function<void(std::chrono::seconds)>;

  /// A host for the pages of `window` on `application`, which both outlive
  /// the pages' widgets; `sleep` is the freeze button's.
  PageHost(toolkit::Application &application, toolkit::Window &window,
           Sleep sleep)
      : application_(&application),
        window_(&window),
        sleep_(std::move(sleep)),
        menu_(application) {}
  PageHost(const PageHost &) = delete;
  PageHost &operator=(const PageHost &) = delete;
  PageHost(PageHost &&) = delete;
  PageHost &operator=(PageHost &&) = delete;
  ~PageHost() = default;

  /// The application the demo's window is on.
  [[nodiscard]] toolkit::Application &App() const { return *application_; }
  /// The demo's window.
  [[nodiscard]] toolkit::Window &Win() const { return *window_; }
  /// What the demo decides: the count and the fruit.
  [[nodiscard]] DemoState &State() { return state_; }
  /// What the freeze button does for its time.
  [[nodiscard]] const Sleep &Freeze() const { return sleep_; }
  /// The pop-up menu of the Controls page.
  [[nodiscard]] toolkit::PopUpMenu<std::string> &Menu() { return menu_; }

  /// The stack sidebar that the Window parts page's Sidebar section sets, or
  /// none before it is attached.
  [[nodiscard]] toolkit::StackSidebar *Sidebar() const { return sidebar_; }
  /// Names the stack sidebar of the window.
  void SetSidebar(toolkit::StackSidebar *sidebar) { sidebar_ = sidebar; }

  /// Whether the demo's window is still open.
  [[nodiscard]] bool IsOpen() const { return open_; }
  /// The demo's window is closing: runs each `OnClosing` hook, then what its
  /// pages set must not be touched again.
  void Closed() {
    for (const auto &hook : closing_) {
      hook();
    }
    open_ = false;
  }
  /// Adds what runs when the window closes, while its pages are still there.
  void OnClosing(std::function<void()> hook) {
    closing_.push_back(std::move(hook));
  }

  /// Adds what runs when the count changes, besides the count's own label.
  void OnCountChanged(std::function<void(int)> hook) {
    count_hooks_.push_back(std::move(hook));
  }
  /// Runs each count hook with the new count.
  void CountChanged(int count) {
    for (const auto &hook : count_hooks_) {
      hook(count);
    }
  }

 private:
  toolkit::Application *application_;
  toolkit::Window *window_;
  Sleep sleep_;
  DemoState state_;
  toolkit::PopUpMenu<std::string> menu_;
  toolkit::StackSidebar *sidebar_ = nullptr;
  std::vector<std::function<void(int)>> count_hooks_;
  std::vector<std::function<void()>> closing_;
  bool open_ = true;
};

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_PAGES_PAGE_HOST_H_
