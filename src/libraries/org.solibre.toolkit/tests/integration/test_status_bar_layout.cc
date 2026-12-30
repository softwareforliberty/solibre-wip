// Covers: toolkit-polish-2 R3, R4, R5
//
// A full-width status bar's width comes from where the app adds it, and a
// message on a status bar changes the box of nothing outside the bar, as the
// worker lays the window out.
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../loopback_platform.h"
#include "../region_click.h"
#include "api/core_access.h"
#include "core/layout.h"
#include "drawing/geometry.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/button.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/row.h"
#include "solibre/toolkit/split_view.h"
#include "solibre/toolkit/status_bar.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/widget.h"

// The numbers are the spec's: a window 640 wide whose sidebar pane is 200.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Layout;
using solibre::display::RectF;
using solibre::display::SizeD;
using solibre::testing::Expect;
using solibre::toolkit::Align;
using solibre::toolkit::Box;
using solibre::toolkit::Button;
using solibre::toolkit::Column;
using solibre::toolkit::Label;
using solibre::toolkit::Length;
using solibre::toolkit::Row;
using solibre::toolkit::SplitView;
using solibre::toolkit::StatusBar;
using solibre::toolkit::StatusBarSize;
using solibre::toolkit::StatusBarStyle;
using solibre::toolkit::Widget;
using solibre::toolkit::detail::CoreAccess;
using solibre::toolkit::testing::BoxOf;
using solibre::toolkit::testing::Joined;
using solibre::toolkit::testing::RegionClicked;
using solibre::toolkit::testing::StageOptions;

constexpr std::uint32_t kWindow = 1;
constexpr SizeD kWindowSize{.width = 640, .height = 400};
constexpr int kSidebarWidth = 200;

template <typename T>
void Ignore(const T & /*unused*/) {}

// A window of one column, which a case fills, and the worker's layout of it.
class Rig {
 public:
  Rig()
      : joined_(StageOptions{.scale = 1,
                             .desktop = false,
                             .bundle = "",
                             .screen_width = 1280,
                             .screen_height = 720}) {
    joined_.loop->WhenIdle([this] { return joined_.stage.Settle(); });
    auto window = joined_.application.CreateWindow(
        "Layout", {.width = static_cast<int>(kWindowSize.width),
                   .height = static_cast<int>(kWindowSize.height)});
    Expect(window.has_value());
    auto content = window->get().SetContent(std::make_unique<Column>());
    Expect(content.has_value());
    root_ = &content->get();
    Ignore(root_->SetAlign(Align::kStretch));
  }

  [[nodiscard]] Column &Root() { return *root_; }
  [[nodiscard]] Joined &Join() { return joined_; }

  // Adds `child` to `parent`, and gives it as its own type.
  template <typename W>
  W &Put(solibre::toolkit::Container &parent, std::unique_ptr<W> child) {
    auto added = parent.Add(std::move(child));
    Expect(added.has_value());
    return added->get();
  }

  // Adds a full-width bar made with no style to `parent`.
  StatusBar &AddBar(solibre::toolkit::Container &parent) {
    return Put(parent, std::make_unique<StatusBar>(joined_.application));
  }

  // The worker's layout of the window as the app last sent it.
  [[nodiscard]] Layout Laid() {
    return joined_.stage.Laid(joined_.loop->Mirror().Committed(kWindow)->tree,
                              kWindowSize);
  }

  // The box of a widget in the layout `layout`.
  static RectF BoxIn(const Layout &layout, const Widget &widget) {
    return BoxOf(layout, CoreAccess::StateOf(widget).Id());
  }

  // Adds the button whose click is the turn of the app that `Turn` runs a
  // change in; the worker reports it, as it reports any click.
  void AddTrigger() {
    trigger_ = &Put(*root_, std::make_unique<Button>("Trigger"));
    trigger_->OnClicked([this] {
      if (pending_) {
        const std::function<void()> change = std::move(pending_);
        pending_ = nullptr;
        change();
      }
    });
  }

  // Runs `change` in a turn of the app, so that what it changes is sent, and
  // then `after`, once the worker has nothing more to say.
  void Turn(std::function<void()> change, std::function<void()> after) {
    joined_.loop->Then([this, change = std::move(change)] {
      pending_ = change;
      Click();
    });
    joined_.loop->Then(std::move(after));
  }

  // Lets `microseconds` pass, with a turn of the app to run the timers due.
  void Wait(std::int64_t microseconds, std::function<void()> after) {
    joined_.loop->Then([this, microseconds] {
      joined_.stage.Output().Advance(microseconds);
      joined_.stage.Core().OnTime();
      Click();
    });
    joined_.loop->Then(std::move(after));
  }

  void Finish() {
    Expect(joined_.Run() == 1);
    Expect(joined_.loop->Rejected().empty());
  }

 private:
  // The click the worker reports on the trigger.
  void Click() {
    joined_.stage.Output().ToApp(
        RegionClicked(kWindow, CoreAccess::StateOf(*trigger_).Id()));
  }

  Joined joined_;
  Column *root_ = nullptr;
  Button *trigger_ = nullptr;
  std::function<void()> pending_;
};

// A window's split view that fills the column, with a sidebar and a content
// pane, both columns that fill their panes.
struct Panes {
  explicit Panes(Rig &rig) {
    split = &rig.Put(rig.Root(), std::make_unique<SplitView>());
    Ignore(split->SetGrow(1));
    Ignore(split->SetSidebarWidth(kSidebarWidth));
    auto side = split->SetSidebar(std::make_unique<Column>());
    auto page = split->SetContent(std::make_unique<Column>());
    Expect(side.has_value() && page.has_value());
    sidebar = &side->get();
    content = &page->get();
    Ignore(sidebar->SetGrow(1));
    Ignore(content->SetGrow(1));
    Ignore(content->SetAlign(Align::kStretch));
  }

  // The panes the cases read.
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  SplitView *split = nullptr;
  Column *sidebar = nullptr;
  Column *content = nullptr;
  // NOLINTEND(misc-non-private-member-variables-in-classes)
};

// R3: after the split view, the bar has the window content's full width and
// lies below both panes.
void TestABarAfterTheSplitViewSpansTheWindowBelowBothPanes() {
  Rig rig;
  const Panes panes(rig);
  const StatusBar &bar = rig.AddBar(rig.Root());
  rig.Finish();

  const Layout layout = rig.Laid();
  const RectF box = Rig::BoxIn(layout, bar);
  const RectF root = Rig::BoxIn(layout, rig.Root());
  const RectF sidebar = Rig::BoxIn(layout, *panes.sidebar);
  const RectF page = Rig::BoxIn(layout, *panes.content);
  Expect(root.width == 640);
  Expect(box.x == root.x && box.width == 640);
  Expect(box.y >= sidebar.y + sidebar.height);
  Expect(box.y >= page.y + page.height);
}

// R4: in the content pane, the bar has the pane's width and leading edge, lies
// within it, and the sidebar pane keeps the window content's height.
void TestABarInTheContentPaneSpansThatPaneAndLeavesTheSidebarFullHeight() {
  Rig rig;
  const Panes panes(rig);
  const StatusBar &bar = rig.AddBar(*panes.content);
  rig.Finish();

  const Layout layout = rig.Laid();
  const RectF box = Rig::BoxIn(layout, bar);
  const RectF page = Rig::BoxIn(layout, *panes.content);
  const RectF sidebar = Rig::BoxIn(layout, *panes.sidebar);
  Expect(page.x > kSidebarWidth && page.x < kSidebarWidth + 16);
  Expect(box.x == page.x && box.width == page.width);
  Expect(box.y >= page.y && box.y + box.height <= page.y + page.height);
  Expect(sidebar.width == kSidebarWidth);
  Expect(sidebar.height == Rig::BoxIn(layout, rig.Root()).height);
}

// What a message must leave as it was: the frame the bar is in, the widget
// beside the frame and the frame's other child, and for a full-width bar the
// bar's own box.
struct Boxes {
  RectF frame;
  RectF beside;
  RectF room;
  RectF bar;
};

// A row of a framed column ending in a bar of `style`, and beside it a framed
// label.
class BesideWidget {
 public:
  explicit BesideWidget(StatusBarStyle style) {
    rig_.AddTrigger();
    Row &line = rig_.Put(rig_.Root(), std::make_unique<Row>());
    Ignore(line.SetAlign(Align::kStretch));
    frame_ = &rig_.Put(line, std::make_unique<Column>());
    Ignore(frame_->SetBorder("field.border", 1));
    Ignore(frame_->SetGrow(1));
    Ignore(frame_->SetHeight(Length::Units(120)));
    room_ = &rig_.Put(*frame_, std::make_unique<Box>());
    Ignore(room_->SetGrow(1));
    bar_ = &rig_.Put(
        *frame_, std::make_unique<StatusBar>(rig_.Join().application, style));
    if (style.IsFullWidth()) {
      // Widgets that ask for room, as a bar's usually do: the bar's width
      // must not depend on them showing.
      Expect(
          bar_->Add(std::make_unique<Label>("A label of the bar")).has_value());
      Expect(bar_->Add(std::make_unique<Label>("Another label in it"))
                 .has_value());
    }
    Column &other = rig_.Put(line, std::make_unique<Column>());
    Ignore(other.SetBorder("field.border", 1));
    Ignore(other.SetGrow(1));
    beside_ = &rig_.Put(other, std::make_unique<Label>("Beside"));
  }

  // Shows a long message, replaces it with another while it shows, ends that
  // with `ClearMessage`, shows a third and lets it run out, and gives the boxes
  // before, while each shows, after each ending.
  std::vector<Boxes> Run() {
    std::vector<Boxes> seen;
    const auto note = [this, &seen] { seen.push_back(Measure()); };
    rig_.Turn([] {}, note);
    rig_.Turn([this] { Show(); }, note);
    rig_.Turn([this] { Show('n'); }, note);
    rig_.Turn([this] { bar_->ClearMessage(); }, note);
    rig_.Turn([this] { Show(); }, note);
    rig_.Wait(2000000, note);
    rig_.Finish();
    // The message did reach the worker, so the boxes above had it to react to.
    Expect(solibre::toolkit::testing::TextNode(*rig_.Join().loop, Message()) !=
           0);
    return seen;
  }

 private:
  static std::string Message(char letter = 'm') {
    return std::string(80, letter) + " is a long message";
  }

  void Show(char letter = 'm') {
    Expect(bar_->ShowMessage(Message(letter), std::chrono::seconds{1})
               .has_value());
  }

  Boxes Measure() {
    const Layout layout = rig_.Laid();
    return {.frame = Rig::BoxIn(layout, *frame_),
            .beside = Rig::BoxIn(layout, *beside_),
            .room = Rig::BoxIn(layout, *room_),
            .bar = Rig::BoxIn(layout, *bar_)};
  }

  Rig rig_;
  Column *frame_ = nullptr;
  Box *room_ = nullptr;
  StatusBar *bar_ = nullptr;
  Label *beside_ = nullptr;
};

// Whether the boxes outside the bar are those of the first.
void ExpectOutsideTheBarUnchanged(const std::vector<Boxes> &seen) {
  Expect(seen.size() == 6);
  for (const Boxes &boxes : seen) {
    Expect(boxes.frame == seen.at(0).frame);
    Expect(boxes.beside == seen.at(0).beside);
    Expect(boxes.room == seen.at(0).room);
  }
}

// R5: a full-width bar changes no box outside it, and keeps its own.
void TestAMessageOnAFullWidthBarMovesNothingOutsideIt() {
  BesideWidget sample(StatusBarStyle::FullWidth(StatusBarSize::kSmall));
  const std::vector<Boxes> seen = sample.Run();
  ExpectOutsideTheBarUnchanged(seen);
  for (const Boxes &boxes : seen) {
    Expect(boxes.bar == seen.at(0).bar);
  }
}

// R5: a short bar changes no box outside it, and takes no room.
void TestAMessageOnAShortBarMovesNothingOutsideIt() {
  BesideWidget sample(StatusBarStyle::Short());
  ExpectOutsideTheBarUnchanged(sample.Run());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestABarAfterTheSplitViewSpansTheWindowBelowBothPanes();
  TestABarInTheContentPaneSpansThatPaneAndLeavesTheSidebarFullHeight();
  TestAMessageOnAFullWidthBarMovesNothingOutsideIt();
  TestAMessageOnAShortBarMovesNothingOutsideIt();
  return check_status();
}
