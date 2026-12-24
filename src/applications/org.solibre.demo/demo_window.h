// The demo's window (toolkit-showcase R28 to R33): a split view of a stack
// sidebar and a page stack of the eight pages, built from the toolkit's public
// classes alone, and wired to what the demo decides.
#ifndef SOLIBRE_DEMO_DEMO_WINDOW_H_
#define SOLIBRE_DEMO_DEMO_WINDOW_H_

#include <chrono>
#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/file_chooser.h>
#include <solibre/toolkit/page_stack.h>
#include <solibre/toolkit/scroll_view.h>
#include <solibre/toolkit/split_view.h>
#include <solibre/toolkit/stack_sidebar.h>
#include <solibre/toolkit/widget.h>
#include <solibre/toolkit/window.h>

#include "pages/page_host.h"
#include "pages/section.h"

namespace solibre::demo {

class DemoWindow {
 public:
  /// What the freeze button does for its time: blocks the event loop, so a
  /// test can pass a function that only records the time.
  using Sleep = std::function<void(std::chrono::seconds)>;

  /// Makes the `Toolkit Demo` window on `application`, which must be
  /// connected, and wires its pages, whose Open and Save buttons make their
  /// windows with `choosers`. `choosers` must outlive the application's loop,
  /// as the callbacks the pages set use it; the pages' own state lives as long
  /// as any callback holds it. The rule that was broken when a call of the
  /// toolkit fails.
  [[nodiscard]] static std::expected<std::unique_ptr<DemoWindow>,
                                     toolkit::Error>
  Make(toolkit::Application &application, toolkit::FileChoosers &choosers,
       Sleep sleep);

  DemoWindow(const DemoWindow &) = delete;
  DemoWindow &operator=(const DemoWindow &) = delete;
  DemoWindow(DemoWindow &&) = delete;
  DemoWindow &operator=(DemoWindow &&) = delete;
  ~DemoWindow() = default;

  /// The window's content, the split view that holds the sidebar and the
  /// pages.
  [[nodiscard]] const toolkit::Widget &Content() const;
  /// How many pages the window has.
  [[nodiscard]] std::size_t PageCount() const { return pages_.size(); }
  /// The page at `index`, a scroll view, or none for an index past the pages.
  [[nodiscard]] const toolkit::Widget *Page(std::size_t index) const;
  /// Shows the page at `index`, as a click on its sidebar row does. The rule
  /// that was broken for an index past the pages.
  [[nodiscard]] std::expected<void, toolkit::Error> ShowPage(std::size_t index);
  /// The index of the page that is shown.
  [[nodiscard]] std::size_t Shown() const;
  /// The mode the window's stack sidebar is in.
  [[nodiscard]] toolkit::SidebarMode SidebarMode() const;

 private:
  DemoWindow() = default;

  [[nodiscard]] std::expected<void, toolkit::Error> Build(
      toolkit::Application &application, toolkit::FileChoosers &choosers,
      Sleep sleep);
  // Attaches the stack sidebar to `split` over `stack`, whose pages `built`
  // and `views` describe, and wires its footer, search, mode and the window's
  // closing.
  [[nodiscard]] std::expected<void, toolkit::Error> AttachSidebar(
      toolkit::Application &application, toolkit::SplitView &split,
      toolkit::PageStack &stack, std::vector<BuiltPage> &built,
      const std::vector<toolkit::ScrollView *> &views);

  std::shared_ptr<PageHost> host_;
  toolkit::Window *window_ = nullptr;
  const toolkit::Widget *content_ = nullptr;
  toolkit::PageStack *stack_ = nullptr;
  std::vector<const toolkit::Widget *> pages_;
};

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_DEMO_WINDOW_H_
