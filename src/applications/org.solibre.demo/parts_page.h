// The demo's `Parts` tab (toolkit-parts R62): the toolbar, the pop-up menu, the
// search field, the breadcrumb bar, the separator, the app icon, the icon tile,
// the link and the status bar, and the inspector, dialog and options windows
// its buttons open. Built from the toolkit's public classes alone.
#ifndef SOLIBRE_DEMO_PARTS_PAGE_H_
#define SOLIBRE_DEMO_PARTS_PAGE_H_

#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

// jscpd:ignore-start (a header names the headers it uses)
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/dialog.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/pop_up_menu.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/status_bar.h>
#include <solibre/toolkit/tab_view.h>
#include <solibre/toolkit/toolbar.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

#include "core/demo_state.h"

namespace solibre::demo {

class PartsPage {
 public:
  /// Adds the `Parts` tab to `tabs`, a tab view of the demo's `window` on
  /// `application`, both of which outlive the page, with `state` giving the
  /// count and the status text the page keeps up. The rule that was broken when
  /// a call of the toolkit fails.
  [[nodiscard]] static std::expected<std::unique_ptr<PartsPage>, toolkit::Error>
  Add(toolkit::Application &application, toolkit::Window &window,
      toolkit::TabView &tabs, DemoState &state);

  PartsPage(const PartsPage &) = delete;
  PartsPage &operator=(const PartsPage &) = delete;
  PartsPage(PartsPage &&) = delete;
  PartsPage &operator=(PartsPage &&) = delete;
  ~PartsPage() = default;

  /// The count changed: the inspector, when it is open, shows it.
  void CountChanged();

 private:
  PartsPage(toolkit::Application &application, toolkit::Window &window,
            DemoState &state);

  [[nodiscard]] std::expected<void, toolkit::Error> Build(
      toolkit::TabView &tabs);
  [[nodiscard]] std::expected<void, toolkit::Error> AddToolbarParts(
      toolkit::Toolbar &toolbar);
  [[nodiscard]] std::expected<void, toolkit::Error> AddBodyParts(
      toolkit::Column &body);
  [[nodiscard]] std::expected<void, toolkit::Error> AddIcons(toolkit::Row &row);
  void ShowStatus();
  void ShowDialog();
  void ShowInspector();
  void ShowOptions();
  void Answered(std::optional<std::string_view> title);

  toolkit::Application *application_;
  toolkit::Window *window_;
  DemoState *state_;
  toolkit::PopUpMenu<std::string> menu_;
  toolkit::StatusBar *status_ = nullptr;
  toolkit::DialogHandle dialog_;
  toolkit::Window *inspector_ = nullptr;
  toolkit::Label *inspector_count_ = nullptr;
  toolkit::Window *options_ = nullptr;
  // Whether the demo's window is still open: a pop-up that answers none as
  // its window closes finds the status bar gone.
  bool open_ = true;
};

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_PARTS_PAGE_H_
