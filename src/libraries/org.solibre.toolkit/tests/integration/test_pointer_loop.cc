// Covers: canvas-slider R1, R2, R5, R11
//
// A pointer area over the loopback: the worker forwards what is done to it and
// draws only what the app sends, and only the innermost box under a press
// hears it. A step of the test runs before the app hears anything, which is
// how the app's turn is held back.
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../loopback_platform.h"
#include "api/core_access.h"
#include "core/layout.h"
#include "drawing/geometry.h"
#include "protocol/worker.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/button.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/pointer_area.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/widget.h"

// The numbers are sizes, in units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes)
namespace {

namespace worker_if = solibre::display::protocol::worker;
using solibre::display::RectF;
using solibre::display::SizeD;
using solibre::testing::Expect;
using solibre::toolkit::Box;
using solibre::toolkit::Button;
using solibre::toolkit::Column;
using solibre::toolkit::Length;
using solibre::toolkit::PointerArea;
using solibre::toolkit::PointerEvent;
using solibre::toolkit::PointerPhase;
using solibre::toolkit::Widget;
using solibre::toolkit::detail::CoreAccess;
using solibre::toolkit::testing::At;
using solibre::toolkit::testing::BoxOf;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::StageOptions;

constexpr std::uint32_t kWindow = 1;
constexpr SizeD kWindowSize{.width = 400, .height = 400};

using Phases = std::vector<PointerPhase>;

// A column in a window of the worker's, over which a case places an area.
struct Rig : JoinedRig {
  Rig()
      // jscpd:ignore-start (each case's rig joins a window of its own to a
      // worker's screen)
      : JoinedRig(StageOptions{.scale = 1,
                               .desktop = false,
                               .bundle = "",
                               .screen_width = 1280,
                               .screen_height = 720}) {
    Loop().WhenIdle([this] { return Worker().Settle(); });
    Worker().KeepFrames();
    auto window = joined.application.CreateWindow(
        "Pointer", {.width = static_cast<int>(kWindowSize.width),
                    .height = static_cast<int>(kWindowSize.height)});
    Expect(window.has_value());
    // jscpd:ignore-end
    auto content = window->get().SetContent(std::make_unique<Column>());
    Expect(content.has_value());
    root = &content->get();
  }

  // A filled box of 100 by 50 units.
  static std::unique_ptr<Box> Block() {
    auto block = std::make_unique<Box>();
    Expect(block->SetWidth(Length::Units(100)).has_value());
    Expect(block->SetHeight(Length::Units(50)).has_value());
    Expect(block->SetFill("card.fill").has_value());
    return block;
  }

  // The box of `widget` in the worker's layout of what the app last sent.
  [[nodiscard]] RectF BoxOfWidget(const Widget &widget) {
    return BoxOf(
        Worker().Laid(Loop().Mirror().Committed(kWindow)->tree, kWindowSize),
        CoreAccess::StateOf(widget).Id());
  }

  // The worker's `kind` of the left button at the middle of `widget`.
  void Send(worker_if::PointerKind kind, const Widget &widget) {
    worker_if::Pointer pointer = At(kind, BoxOfWidget(widget), kWindow);
    if (kind == worker_if::PointerKind::kMotion) {
      pointer.button = worker_if::Button::kNone;
    }
    Expect(Worker().Core().OnCore(pointer).has_value());
  }

  void Press(const Widget &widget) {
    Send(worker_if::PointerKind::kPress, widget);
    Send(worker_if::PointerKind::kRelease, widget);
  }

  Column *root = nullptr;
};

// An area in `parent` over `content`, whose events go to `heard`.
PointerArea &AreaOver(Column &parent, std::unique_ptr<Widget> content,
                      Phases &heard) {
  auto added = parent.Add(std::make_unique<PointerArea>());
  Expect(added.has_value());
  PointerArea &area = added->get();
  Expect(area.SetContent(std::move(content)).has_value());
  area.OnPointer(
      [&heard](const PointerEvent &event) { heard.push_back(event.phase); });
  return area;
}

// Covers: canvas-slider R1, R2
void TestAPressDragAndReleaseReachTheAppAndTheFrameWaitsForIt() {
  Rig rig;
  auto content = Rig::Block();
  Box &block = *content;
  Phases heard;
  PointerArea &area = AreaOver(*rig.root, std::move(content), heard);
  area.OnPointer([&heard, &block](const PointerEvent &event) {
    heard.push_back(event.phase);
    Expect(block.SetFill("accent").has_value());
  });
  std::vector<std::uint32_t> before;

  rig.Loop().Then([&] {
    before = rig.Worker().Frame(kWindow).pixels;
    rig.Send(worker_if::PointerKind::kPress, area);
    rig.Send(worker_if::PointerKind::kMotion, area);
    rig.Send(worker_if::PointerKind::kRelease, area);
    while (rig.Worker().Settle()) {
    }
    Expect(rig.Worker().Output().Count("app box-pointer ") == 3);
    Expect(rig.Worker().Frame(kWindow).pixels == before);
    Expect(heard.empty());
  });
  rig.Loop().Then([&] {
    Expect(heard == Phases{PointerPhase::kPress, PointerPhase::kDrag,
                           PointerPhase::kRelease});
    Expect(rig.Worker().Frame(kWindow).pixels != before);
  });

  rig.RunWithNothingRejected();
}

// Covers: canvas-slider R5, R11
void TestAControlInsideTakesItsOwnPressesAndTheInnermostAreaHears() {
  Rig rig;
  auto column = std::make_unique<Column>();
  Column &inside = *column;
  Phases outer;
  const PointerArea &outer_area = AreaOver(*rig.root, std::move(column), outer);
  Phases inner;
  const PointerArea &inner_area = AreaOver(inside, Rig::Block(), inner);
  auto added = inside.Add(std::make_unique<Button>("Control"));
  Expect(added.has_value());
  Button &button = added->get();
  int clicks = 0;
  button.OnClicked([&clicks] { ++clicks; });
  Expect(&outer_area != &inner_area);

  rig.Loop().Then([&] { rig.Press(button); });
  rig.Loop().Then([&] {
    Expect(clicks == 1);
    Expect(outer.empty() && inner.empty());
    rig.Press(inner_area);
  });
  rig.Loop().Then([&] {
    Expect(inner == Phases{PointerPhase::kPress, PointerPhase::kRelease});
    Expect(outer.empty());
  });

  rig.RunWithNothingRejected();
}

// Covers: canvas-slider R5, R11
void TestADisabledAreaHearsNothingAndNeitherDoesTheOneAroundIt() {
  Rig rig;
  auto column = std::make_unique<Column>();
  Column &inside = *column;
  Phases outer;
  [[maybe_unused]] const PointerArea &outer_area =
      AreaOver(*rig.root, std::move(column), outer);
  Phases inner;
  PointerArea &inner_area = AreaOver(inside, Rig::Block(), inner);
  Expect(inner_area.SetEnabled(false).has_value());

  rig.Loop().Then([&] { rig.Press(inner_area); });
  rig.Loop().Then([&] { Expect(outer.empty() && inner.empty()); });

  rig.RunWithNothingRejected();
}

}  // namespace

int main() {
  TestAPressDragAndReleaseReachTheAppAndTheFrameWaitsForIt();
  TestAControlInsideTakesItsOwnPressesAndTheInnermostAreaHears();
  TestADisabledAreaHearsNothingAndNeitherDoesTheOneAroundIt();
  return check_status();
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes)
