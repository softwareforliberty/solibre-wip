#include "pages/window_parts_page.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>

// jscpd:ignore-start (the pages share the toolkit headers they all use)
#include <solibre/toolkit/box.h>
#include <solibre/toolkit/breadcrumb_bar.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/search_field.h>
#include <solibre/toolkit/select.h>
#include <solibre/toolkit/sidebar_list.h>
#include <solibre/toolkit/stack_sidebar.h>
#include <solibre/toolkit/status_bar.h>
#include <solibre/toolkit/switch.h>
#include <solibre/toolkit/tab_view.h>
#include <solibre/toolkit/toolbar.h>
#include <solibre/toolkit/types.h>
// jscpd:ignore-end

#include "core/demo_state.h"
#include "demo_result.h"
#include "pages/page_host.h"
#include "pages/section.h"

// The numbers and texts are the Window parts page's own, as the spec gives
// them.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::demo {
namespace {

using toolkit::AddTo;
using toolkit::AlignSelf;
using toolkit::All;
using toolkit::Button;
using toolkit::Column;
using toolkit::FirstError;
using toolkit::Label;
using toolkit::Length;
using toolkit::ParentClick;
using toolkit::SidebarMode;

constexpr int kFrameHeight = 160;
constexpr int kTabsHeight = 120;
constexpr int kMostShown = 4;
constexpr int kAutoFull = 520;
constexpr int kAutoCompact = 720;

enum class ModeChoice : int { kAutomatic, kFull, kCompact, kHidden };

// The Toolbar and status bar section: a framed column of a toolbar with a
// button and a search field, room, and a status bar echoing the search.
Result<void> AddBars(PageHost &host, Column &section) {
  const auto frame = AddTo(section, std::make_unique<Column>());
  if (!frame) {
    return std::unexpected(frame.error());
  }
  const auto bar = AddTo(frame->get(), std::make_unique<toolkit::Toolbar>());
  const auto room = AddTo(frame->get(), std::make_unique<toolkit::Box>());
  const auto status =
      AddTo(frame->get(), std::make_unique<toolkit::StatusBar>(host.App()));
  if (const auto failed = FirstError(bar, room, status)) {
    return std::unexpected(*failed);
  }
  const auto action = bar->get().Add(std::make_unique<Button>("Action"));
  const auto search = bar->get().Add(std::make_unique<toolkit::SearchField>());
  if (const auto failed = FirstError(action, search)) {
    return std::unexpected(*failed);
  }
  search->get().SetFirstFocus(false);
  toolkit::StatusBar *const echo = &status->get();
  search->get().OnEdited(
      [echo](const std::string &text) -> std::optional<std::string> {
        [[maybe_unused]] const auto set =
            echo->SetText(DemoState::Caption("Search", text));
        return std::nullopt;
      });
  return All({frame->get().SetBorder("field.border", 1),
              frame->get().SetHeight(Length::Units(kFrameHeight)),
              bar->get().SetEdgeLine(true), action->get().SetShrink(0),
              search->get().SetGrow(1), room->get().SetGrow(1),
              status->get().SetEdgeLine(true),
              status->get().SetText(DemoState::Caption("Search", ""))});
}

// The Breadcrumb bar section: five segments, the last four shown at most.
Result<void> AddBreadcrumbs(Column &section) {
  const auto crumbs =
      AddTo(section, std::make_unique<toolkit::BreadcrumbBar>());
  if (!crumbs) {
    return std::unexpected(crumbs.error());
  }
  return All({crumbs->get().SetSegments(
                  {"Home", "Documents", "Projects", "Solibre", "Notes"}),
              crumbs->get().SetMostShown(kMostShown)});
}

// The Menu bar section: where to look for it.
Result<void> AddMenuBar(Column &section) {
  const auto text = AddParagraph(
      section, "The app menu and Edit above are Menus of MenuItems.");
  if (!text) {
    return std::unexpected(text.error());
  }
  return {};
}

// The Tab view section: two tabs, each a line of text.
Result<void> AddTabs(Column &section) {
  const auto tabs = AddTo(section, std::make_unique<toolkit::TabView>());
  if (!tabs) {
    return std::unexpected(tabs.error());
  }
  const auto first =
      tabs->get().AddTab("First", std::make_unique<Label>("The first tab."));
  const auto second =
      tabs->get().AddTab("Second", std::make_unique<Label>("The second tab."));
  if (const auto failed = FirstError(first, second)) {
    return std::unexpected(*failed);
  }
  return tabs->get().SetHeight(Length::Units(kTabsHeight));
}

// What each choice of the mode select does to the window's sidebar.
void ApplyMode(toolkit::StackSidebar &sidebar, ModeChoice choice) {
  switch (choice) {
    case ModeChoice::kFull:
      toolkit::Ignore(sidebar.SetMode(SidebarMode::Full()));
      return;
    case ModeChoice::kCompact:
      toolkit::Ignore(sidebar.SetMode(SidebarMode::Compact()));
      return;
    case ModeChoice::kHidden:
      toolkit::Ignore(sidebar.SetMode(SidebarMode::Hidden()));
      return;
    case ModeChoice::kAutomatic:
      break;
  }
  toolkit::Ignore(sidebar.SetMode(SidebarMode::Auto(kAutoFull, kAutoCompact)));
}

// The Sidebar section: what this window's sidebar is made of, a switch for
// what a click on a page row does, and a select of its mode.
Result<void> AddSidebar(const std::shared_ptr<PageHost> &host,
                        Column &section) {
  const auto text = AddParagraph(
      section,
      "This window is a SplitView of a StackSidebar over a PageStack, which "
      "lists a SidebarList of the pages.");
  const auto shows = AddTo(
      section, std::make_unique<toolkit::Switch>("Selecting a page shows it"));
  auto mode = std::make_unique<toolkit::Select<int>>(host->App());
  if (const auto failed = FirstError(text, shows)) {
    return std::unexpected(*failed);
  }
  if (const auto set = All(
          {mode->AddOption("Automatic",
                           static_cast<int>(ModeChoice::kAutomatic)),
           mode->AddOption("Full", static_cast<int>(ModeChoice::kFull)),
           mode->AddOption("Compact", static_cast<int>(ModeChoice::kCompact)),
           mode->AddOption("Hidden", static_cast<int>(ModeChoice::kHidden)),
           mode->SetSelected(static_cast<int>(ModeChoice::kAutomatic))});
      !set) {
    return std::unexpected(set.error());
  }
  const auto modes = AddTo(section, std::move(mode));
  if (!modes) {
    return std::unexpected(modes.error());
  }
  shows->get().OnFlipped([host](bool on) {
    if (toolkit::StackSidebar *const sidebar = host->Sidebar()) {
      sidebar->SetParentClick(on ? ParentClick::kShowsPage
                                 : ParentClick::kOnlyExpands);
    }
  });
  modes->get().OnChanged([host](int value) {
    if (toolkit::StackSidebar *const sidebar = host->Sidebar()) {
      ApplyMode(*sidebar, static_cast<ModeChoice>(value));
    }
  });
  return All(
      {shows->get().SetOn(true), modes->get().SetAlignSelf(AlignSelf::kStart)});
}

}  // namespace

Result<BuiltPage> BuildWindowPartsPage(const std::shared_ptr<PageHost> &host) {
  auto page = PageBuilder::Make("Window parts");
  if (!page) {
    return std::unexpected(page.error());
  }
  if (const auto built =
          All({InSection(*page, "Toolbar and status bar",
                         [&host](Column &section) {
                           return AddBars(*host, section);
                         }),
               InSection(*page, "Breadcrumb bar", AddBreadcrumbs),
               InSection(*page, "Menu bar", AddMenuBar),
               InSection(*page, "Tab view", AddTabs),
               InSection(*page, "Sidebar",
                         [&host](Column &section) {
                           return AddSidebar(host, section);
                         })});
      !built) {
    return std::unexpected(built.error());
  }
  return page->Finish();
}

}  // namespace solibre::demo
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
