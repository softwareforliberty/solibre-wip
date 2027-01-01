// Covers: basic-widgets R1, R3, R15, R16, R17
//
// A collapsible section with the real worker: the press and keys that toggle
// it, the content it hides, and how its header is drawn.
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../services/org.solibre.display/tests/render/reference.h"
#include "../api/harness.h"
#include "../app_rig.h"
#include "../loopback_platform.h"
#include "../replaced_worker.h"
#include "api/core_access.h"
#include "core/frame.h"
#include "core/layout.h"
#include "core/scene_tree.h"
#include "core/tokens.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/collapsible_section.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/sidebar_list.h"
#include "solibre/toolkit/stock_icon.h"
#include "solibre/toolkit/text_field.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/widget.h"
#include "solibre/toolkit/window.h"

// The numbers are the spec's Looks and keysyms.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
namespace worker_if = solibre::display::protocol::worker;
// jscpd:ignore-start (each test names the symbols it uses)
using solibre::display::ControlStates;
using solibre::display::Layout;
using solibre::display::NodeId;
using solibre::display::RectF;
using solibre::display::SizeD;
using solibre::display::StatesOf;
using solibre::display::Variant;
using solibre::display::testing::Image;
using solibre::testing::Expect;
using solibre::toolkit::CollapsibleSection;
using solibre::toolkit::Column;
using solibre::toolkit::Label;
using solibre::toolkit::Length;
using solibre::toolkit::RowIcon;
using solibre::toolkit::SidebarList;
using solibre::toolkit::SidebarRow;
using solibre::toolkit::StockIcon;
using solibre::toolkit::TextField;
using solibre::toolkit::Window;
using solibre::toolkit::detail::CoreAccess;
using solibre::toolkit::testing::AppStage;
using solibre::toolkit::testing::BoxOf;
using solibre::toolkit::testing::Click;
using solibre::toolkit::testing::FocusWindow;
using solibre::toolkit::testing::GiveTheWorker;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Joined;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::KeepFrames;
using solibre::toolkit::testing::SentToANewWorker;
// jscpd:ignore-end

constexpr std::uint32_t kWindow = 1;
constexpr SizeD kWindowSize{.width = 320, .height = 240};
constexpr int kWidth = 200;
constexpr std::uint32_t kSpaceKey = 0x20;
constexpr std::uint32_t kEnterKey = 0xff0d;
constexpr std::uint32_t kTabKey = 0xff09;
constexpr std::uint32_t kLeftKey = 0xff51;
constexpr std::uint32_t kSuperKey = 0xffeb;

// A window of one column, on the sidebar's fill, holding a section titled
// "Sound", with the theme's chevrons.
class Rig : public JoinedRig {
 public:
  Rig() : JoinedRig(AppStage("")) {
    auto &icons = joined.loop->IconFiles();
    icons.AddThemeIcon(icons.theme, "chevron-down", 16);
    icons.AddThemeIcon(icons.theme, "chevron-right", 16);
    KeepFrames(*this);
    constexpr solibre::toolkit::Size kSize{.width = 320, .height = 240};
    Window &window = joined.application.CreateWindow("Sections", kSize)->get();
    auto column = std::make_unique<Column>();
    Expect(column->SetFill("sidebar.fill").has_value());
    root_ = &window.SetContent(std::move(column))->get();
    auto made = CollapsibleSection::Make(joined.application, "Sound");
    Expect(made.has_value());
    section_ = &root_->Add(std::move(*made))->get();
    Expect(section_->SetWidth(Length::Units(kWidth)).has_value());
  }

  [[nodiscard]] Column &Root() { return *root_; }
  [[nodiscard]] CollapsibleSection &Section() { return *section_; }

  // The worker's layout of the window as the app last sent it.
  [[nodiscard]] Layout Laid() {
    return Worker().Laid(Loop().Mirror().Committed(kWindow)->tree, kWindowSize);
  }

  // The button named `name`, as the app last sent it.
  [[nodiscard]] std::uint32_t Button(const std::string &name) const {
    std::uint32_t node = 0;
    for (const auto &message : Loop().Sent()) {
      if (const auto *set = std::get_if<app::SetButton>(&message);
          set != nullptr && set->item.label == name) {
        node = set->node;
      }
    }
    Expect(node != 0);
    return node;
  }

  [[nodiscard]] std::uint32_t Header() const {
    return Button(section_->IsExpanded() ? "Collapse Sound" : "Expand Sound");
  }

  [[nodiscard]] RectF Box(std::uint32_t node) { return BoxOf(Laid(), node); }

  void ClickHeader() { Click(Worker(), Box(Header())); }

  // The window drawn whole, with `node` in `states`.
  [[nodiscard]] Image Drawn(Variant variant, NodeId node = 0,
                            ControlStates states = {}) {
    const StatesOf of = [node, states](NodeId each) {
      return each == node ? states : ControlStates{};
    };
    return Worker().Drawn(Loop().Mirror().Committed(kWindow)->tree, kWindowSize,
                          variant, &of);
  }

  // A key of the window, pressed and released.
  void Tap(std::uint32_t keysym, const std::string &text = "") {
    for (const bool pressed : {true, false}) {
      Send(keysym, text, pressed);
    }
  }

  // Super+Z, with both keys released.
  void Undo() {
    Send(kSuperKey, "", true);
    Tap(0x7a, "z");
    Send(kSuperKey, "", false);
  }

 private:
  void Send(std::uint32_t keysym, const std::string &text, bool pressed) {
    Expect(Worker()
               .Core()
               .OnCore(worker_if::Key{.window = kWindow,
                                      .keysym = keysym,
                                      .text = text,
                                      .pressed = pressed})
               .has_value());
  }

  Column *root_ = nullptr;
  CollapsibleSection *section_ = nullptr;
};

// The pixels of `image` in `box`, `width` units from its leading edge.
std::vector<std::uint32_t> Cut(const Image &image, const RectF &box,
                               int width) {
  std::vector<std::uint32_t> cut;
  const int top = static_cast<int>(box.y);
  const int left = static_cast<int>(box.x);
  for (int y = top; y < top + static_cast<int>(box.height); ++y) {
    for (int x = left; x < left + width; ++x) {
      cut.push_back(image.At(x, y));
    }
  }
  return cut;
}

// R1, R17: a click reaches the app, and the worker draws the section
// collapsed only once the app has sent it.
void TestAClickIsDrawnOnlyOnceTheAppHasAnswered() {
  Rig rig;
  const Label &content =
      rig.Section().SetContent(std::make_unique<Label>("Inside"))->get();
  const std::uint32_t inside = CoreAccess::StateOf(content).Id();
  std::vector<bool> heard;
  rig.Section().OnToggled(
      [&heard](bool expanded) { heard.push_back(expanded); });
  RectF box;
  std::vector<std::uint32_t> before;
  rig.Loop().Then([&] {
    box = rig.Box(inside);
    before = Cut(rig.Worker().Frame(kWindow), box, 100);
    rig.ClickHeader();
    Expect(heard.empty());
    Expect(Cut(rig.Worker().Frame(kWindow), box, 100) == before);
  });
  rig.Loop().Then([&] {
    Expect(heard == std::vector<bool>{false});
    Expect(Cut(rig.Worker().Frame(kWindow), box, 100) != before);
  });
  rig.RunWithNothingRejected();
}

// R1, R17: Space and Enter on the focused header toggle it.
void TestSpaceAndEnterToggleTheFocusedHeader() {
  Rig rig;
  std::vector<bool> heard;
  rig.Section().OnToggled(
      [&heard](bool expanded) { heard.push_back(expanded); });
  rig.Loop().Then([&rig] {
    FocusWindow(rig, kWindow);
    rig.Tap(kTabKey);
    rig.Tap(kSpaceKey, " ");
  });
  rig.Loop().Then([&rig] { rig.Tap(kEnterKey); });
  rig.RunWithNothingRejected();

  Expect(heard == std::vector<bool>{false, true});
}

// R15: a collapsed section is as high as its header, content or not.
void TestACollapsedSectionIsAsHighAsItsHeader() {
  Rig rig;
  Expect(
      rig.Section().SetContent(std::make_unique<Label>("Inside")).has_value());
  const std::uint32_t section = CoreAccess::StateOf(rig.Section()).Id();
  float expanded = 0;
  rig.Loop().Then([&] {
    expanded = static_cast<float>(rig.Box(section).height);
    rig.ClickHeader();
  });
  rig.Loop().Then([&] {
    Expect(expanded > 28 + 8);
    Expect(rig.Box(section).height == 28);
    Expect(rig.Box(rig.Header()).height == 28);
  });
  rig.RunWithNothingRejected();
}

// Looks: the header is as wide as the section, and the content 8 below it, not
// indented.
void TestTheHeaderSpansTheSectionWithTheContentEightBelow() {
  Rig rig;
  const Label &content =
      rig.Section().SetContent(std::make_unique<Label>("Inside"))->get();
  rig.RunWithNothingRejected();

  const RectF head = rig.Box(rig.Header());
  const RectF inside = rig.Box(CoreAccess::StateOf(content).Id());
  Expect(head.width == kWidth);
  Expect(inside.y == head.y + head.height + 8);
  Expect(inside.x == head.x);
  Expect(inside.width == kWidth);
}

// A section over a field, which hears whether it has the focus.
// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct WithAField {
  Rig rig;
  TextField *field = nullptr;
  bool focused = false;

  WithAField() {
    field = &rig.Section().SetContent(std::make_unique<TextField>())->get();
    field->OnFocusChanged([this](bool now) { focused = now; });
  }

  [[nodiscard]] std::uint32_t Node() const {
    return CoreAccess::StateOf(*field).Id();
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// Control for the case below: the field undoes its typing.
void TestSuperZUndoesTypingInAFieldOfASection() {
  WithAField with;
  with.rig.Loop().Then([&with] {
    FocusWindow(with.rig, kWindow);
    Click(with.rig.Worker(), with.rig.Box(with.Node()));
  });
  with.rig.Loop().Then([&with] {
    with.rig.Tap(0x61, "a");
    with.rig.Tap(0x62, "b");
  });
  with.rig.Loop().Then([&with] {
    Expect(with.field->Text() == "ab");
    with.rig.Undo();
  });
  with.rig.Loop().Then([&with] { Expect(with.field->Text().empty()); });
  with.rig.RunWithNothingRejected();
}

// R16: hidden content takes no press and loses the focus; a field in it keeps
// its text and caret, but not its undo steps.
void TestHiddenContentTakesNoPressAndAFieldKeepsItsTextAndCaret() {
  WithAField with;
  RectF box;
  with.rig.Loop().Then([&] {
    FocusWindow(with.rig, kWindow);
    box = with.rig.Box(with.Node());
    Click(with.rig.Worker(), box);
  });
  with.rig.Loop().Then([&with] {
    with.rig.Tap(0x61, "a");
    with.rig.Tap(0x62, "b");
    with.rig.Tap(kLeftKey);
  });
  with.rig.Loop().Then([&with] {
    Expect(with.focused);
    with.rig.ClickHeader();
  });
  with.rig.Loop().Then([&] {
    Expect(!with.focused);
    Click(with.rig.Worker(), box);
  });
  with.rig.Loop().Then([&with] {
    Expect(!with.focused);
    with.rig.ClickHeader();
  });
  // A pointer's press leaves the header without the keyboard focus, so the
  // first Tab goes to it and the second to the field.
  with.rig.Loop().Then([&with] { with.rig.Tap(kTabKey); });
  with.rig.Loop().Then([&with] { with.rig.Tap(kTabKey); });
  with.rig.Loop().Then([&with] {
    Expect(with.focused);
    with.rig.Undo();
  });
  with.rig.Loop().Then([&with] {
    Expect(with.field->Text() == "ab");
    with.rig.Tap(0x63, "c");
  });
  with.rig.Loop().Then([&with] { Expect(with.field->Text() == "acb"); });
  with.rig.RunWithNothingRejected();
}

// Looks: the header is drawn as a sidebar list's row is, at rest, hovered and
// pressed.
void TestTheHeaderIsDrawnAsASidebarRowIs() {
  Rig rig;
  auto list = std::make_unique<SidebarList<int>>(rig.joined.application);
  Expect(list->SetRows({SidebarRow<int>{
                           .title = "Sound",
                           .icon = RowIcon::Stock(StockIcon::kChevronDown),
                           .value = 1,
                           .keywords = {},
                           .children = {}}})
             .has_value());
  Expect(list->SetWidth(Length::Units(kWidth)).has_value());
  Expect(list->SetGrow(1).has_value());
  const SidebarList<int> &rows = rig.Root().Add(std::move(list))->get();
  rig.RunWithNothingRejected();

  const std::uint32_t header = rig.Header();
  const std::uint32_t row = rig.Button("Sound");
  const RectF head = rig.Box(header);
  // A scrolled row's box is measured from where the list starts.
  RectF other = rig.Box(row);
  other.y += rig.Box(CoreAccess::StateOf(rows).Id()).y;
  Expect(head.height == 28 && other.height == 28);
  const std::vector<ControlStates> states{
      {}, {.hover = true}, {.pressed = true, .hover = true}};
  for (const Variant variant : {Variant::kLight, Variant::kDark}) {
    for (const ControlStates &state : states) {
      Expect(Cut(rig.Drawn(variant, header, state), head, 150) ==
             Cut(rig.Drawn(variant, row, state), other, 150));
    }
  }
  Expect(Cut(rig.Drawn(Variant::kLight), head, 150) !=
         Cut(rig.Drawn(Variant::kDark), head, 150));
}

// R3: a new worker shows a collapsed section collapsed.
void TestAReplacedWorkerShowsTheSameState() {
  Harness harness;
  auto made = CollapsibleSection::Make(harness.App(), "Sound");
  Expect(made.has_value());
  auto placed = harness.MakeWindow().SetContent(std::move(*made));
  Expect(placed.has_value());
  CollapsibleSection &section = placed->get();
  Expect(section.SetContent(std::make_unique<Label>("Inside")).has_value());
  section.SetExpanded(false);
  const auto replayed = SentToANewWorker(harness);
  Joined fresh(AppStage(""));

  GiveTheWorker(replayed, fresh);

  const Layout layout = fresh.stage.Laid(
      fresh.loop->Mirror().Committed(kWindow)->tree, kWindowSize);
  std::uint32_t inside = 0;
  bool named = false;
  for (const auto &message : replayed) {
    if (const auto *text = std::get_if<app::SetText>(&message)) {
      inside = text->text == "Inside" ? text->node : inside;
    }
    const auto *button = std::get_if<app::SetButton>(&message);
    named =
        named || (button != nullptr && button->item.label == "Expand Sound");
  }
  Expect(named);
  Expect(!layout.Box(inside).has_value() || BoxOf(layout, inside).height == 0);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAClickIsDrawnOnlyOnceTheAppHasAnswered();
  TestSpaceAndEnterToggleTheFocusedHeader();
  TestACollapsedSectionIsAsHighAsItsHeader();
  TestTheHeaderSpansTheSectionWithTheContentEightBelow();
  TestSuperZUndoesTypingInAFieldOfASection();
  TestHiddenContentTakesNoPressAndAFieldKeepsItsTextAndCaret();
  TestTheHeaderIsDrawnAsASidebarRowIs();
  TestAReplacedWorkerShowsTheSameState();
  return check_status();
}
