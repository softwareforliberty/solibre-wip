// What the stack sidebar's tests share: a window whose split view holds a page
// stack and a stack sidebar over it, and readers of what the fake worker was
// sent for its rows.
#ifndef TESTS_ORG_SOLIBRE_TOOLKIT_API_STACK_SIDEBAR_RIG_H_
#define TESTS_ORG_SOLIBRE_TOOLKIT_API_STACK_SIDEBAR_RIG_H_

// jscpd:ignore-start (each header names the headers it uses, as the include
// check asks)
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/cxx/expect.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/page_stack.h"
#include "solibre/toolkit/scroll_view.h"
#include "solibre/toolkit/sidebar_list.h"
#include "solibre/toolkit/split_view.h"
#include "solibre/toolkit/stack_sidebar.h"
#include "solibre/toolkit/stock_icon.h"
// jscpd:ignore-end

namespace solibre::toolkit::testing {

inline constexpr const char *kRowFill = "sidebar.item";
inline constexpr const char *kRowFilled = "sidebar.item.fill.selected";

/// What `Build` makes: a split view whose content is a stack of three pages,
/// the second a scroll view with two lines in it, and a stack sidebar over it.
// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Rig {
  SplitView *split = nullptr;
  PageStack *stack = nullptr;
  StackSidebar *sidebar = nullptr;
  ScrollView *scroll = nullptr;
  const Label *second = nullptr;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// A stock folder icon, which every row of the rig has.
inline RowIcon Icon() { return RowIcon::Stock(StockIcon::kFolder); }

/// The rig of the harness's window: the pages Alpha and Beta under the header
/// Pages and Gamma under Other, Beta with one child, `Section Two`.
inline Rig Build(Harness &harness) {
  using solibre::testing::Expect;
  Rig rig;
  rig.split = &ContentOf<SplitView>(harness);
  auto stack = rig.split->SetContent(std::make_unique<PageStack>());
  Expect(stack.has_value());
  rig.stack = &stack->get();
  Expect(rig.stack->AddPage(std::make_unique<Label>("Page Alpha")).has_value());
  auto scroll = rig.stack->AddPage(std::make_unique<ScrollView>());
  Expect(scroll.has_value());
  rig.scroll = &scroll->get();
  auto column = rig.scroll->SetContent(std::make_unique<Column>());
  Expect(column.has_value());
  Expect(column->get().Add(std::make_unique<Label>("Section One")).has_value());
  auto second = column->get().Add(std::make_unique<Label>("Section Two"));
  Expect(second.has_value());
  rig.second = &second->get();
  Expect(rig.stack->AddPage(std::make_unique<Label>("Page Gamma")).has_value());
  auto sidebar = StackSidebar::Attach(harness.App(), *rig.split, *rig.stack);
  Expect(sidebar.has_value());
  rig.sidebar = &sidebar->get();
  Expect(rig.sidebar
             ->SetPage(0, {.title = "Alpha",
                           .icon = Icon(),
                           .header = "Pages",
                           .keywords = {},
                           .children = {}})
             .has_value());
  std::vector<SidebarSection> sections;
  sections.push_back({.title = "Section Two",
                      .keywords = {},
                      .view = *rig.scroll,
                      .target = *rig.second});
  Expect(rig.sidebar
             ->SetPage(1, {.title = "Beta",
                           .icon = Icon(),
                           .header = "Pages",
                           .keywords = {"zebra"},
                           .children = std::move(sections)})
             .has_value());
  Expect(rig.sidebar
             ->SetPage(2, {.title = "Gamma",
                           .icon = Icon(),
                           .header = "Other",
                           .keywords = {},
                           .children = {}})
             .has_value());
  return rig;
}

/// The last `set-button` sent for the row labelled `label`; the test stops if
/// none was sent.
inline display::protocol::app::SetButton ButtonOf(Harness &harness,
                                                  const std::string &label) {
  display::protocol::app::SetButton found;
  bool seen = false;
  for (const auto &button :
       SentOf<display::protocol::app::SetButton>(harness.Platform())) {
    if (button.item.label == label) {
      found = button;
      seen = true;
    }
  }
  solibre::testing::Expect(seen);
  return found;
}

/// The node of the button labelled `label` that `Build`'s rig has after a run:
/// a run gives the same ids each time.
inline std::uint32_t NodeOf(const std::string &label) {
  Harness harness;
  (void)Build(harness);
  solibre::testing::Expect(harness.Run() == 1);
  return ButtonOf(harness, label).node;
}

/// A click on the button `node` of the window.
inline Batch Click(std::uint32_t node) {
  return Messages(display::protocol::app::Region{
      .window = 1,
      .region = node,
      .kind = display::protocol::app::RegionKind::kClicked,
      .count = 1});
}

}  // namespace solibre::toolkit::testing

#endif  // TESTS_ORG_SOLIBRE_TOOLKIT_API_STACK_SIDEBAR_RIG_H_
