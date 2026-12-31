// Covers: image-editor R2, R4, R5, R8, R21
//
// The slider and the pointer area through the public API: the slider's node,
// its range and value, `slid` following as `flipped` does, the 33rd slider
// of a window; the pointer area's region and its events; a scroll view's
// `keep-center`; and lengths up to 32,768 units.
#include <cstdint>
#include <memory>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/pointer_area.h"
#include "solibre/toolkit/scroll_view.h"
#include "solibre/toolkit/slider.h"
#include "solibre/toolkit/types.h"

// jscpd:ignore-start (each file names the symbols it uses)
// The numbers are ids, serials and the ranges of the spec.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Box;
using solibre::toolkit::Error;
using solibre::toolkit::Length;
using solibre::toolkit::PointerArea;
using solibre::toolkit::PointerButton;
using solibre::toolkit::PointerEvent;
using solibre::toolkit::PointerKind;
using solibre::toolkit::ScrollView;
using solibre::toolkit::Slider;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

constexpr std::uint32_t kNode = 1;

// jscpd:ignore-start (a harness helper, as each API test file has)
Slider &SliderIn(Harness &harness, int min, int max, int value) {
  auto content =
      harness.MakeWindow().SetContent(Slider::Make(min, max, value).value());
  Expect(content.has_value());
  return content->get();
}
// jscpd:ignore-end

// jscpd:ignore-start (a node's messages, checked as each widget's test does)
void TestASliderIsASliderNodeOf160By24Units() {
  Harness harness;
  const Slider &slider = SliderIn(harness, -5, 50, 7);
  Expect(slider.Value() == 7);

  Expect(harness.Run() == 1);

  const auto adds = SentOf<app::NodeAdd>(harness.Platform());
  Expect(adds.size() == 1 && adds.at(0).kind == app::NodeKind::kSlider);
  const auto set = LastFor<app::SetSlider>(harness.Platform(), kNode);
  Expect(set.item.role == "slider");
  Expect(set.item.width == 160 && set.item.height == 24);
  Expect(set.min == -5 && set.max == 50 && set.value == 7);
  Expect(set.enabled && set.seen == 0);
}
// jscpd:ignore-end

void TestARangeOfTheWrongOrderOrSizeIsRefused() {
  Expect(Is(Slider::Make(5, 5, 5), Error::kOutOfRange));
  Expect(Is(Slider::Make(6, 5, 5), Error::kOutOfRange));
  Expect(Is(Slider::Make(-32769, 0, 0), Error::kOutOfRange));
  Expect(Is(Slider::Make(0, 32768, 0), Error::kOutOfRange));
  Expect(Slider::Make(-32768, 32767, 0).has_value());
  Expect(Slider::Make(0, 10, 99).value()->Value() == 10);
  Expect(Slider::Make(0, 10, -4).value()->Value() == 0);
}

void TestARefusedSetRangeChangesAndSendsNothing() {
  Harness harness;
  Slider &slider = SliderIn(harness, 0, 100, 80);
  Expect(slider.SetRange(0, 50).has_value());
  Expect(slider.Value() == 50);
  Expect(Is(slider.SetRange(10, 10), Error::kOutOfRange));
  Expect(Is(slider.SetRange(0, 40000), Error::kOutOfRange));
  Expect(Is(slider.SetRange(9, 3), Error::kOutOfRange));
  Expect(slider.Value() == 50);
  Expect(slider.SetValue(500).has_value());
  Expect(slider.Value() == 50);
  Expect(slider.SetValue(-500).has_value());
  Expect(slider.Value() == 0);
  Expect(slider.SetEnabled(false).has_value());

  Expect(harness.Run() == 1);

  const auto sets = SentOf<app::SetSlider>(harness.Platform());
  Expect(sets.size() == 1);
  Expect(sets.at(0).min == 0 && sets.at(0).max == 50 && sets.at(0).value == 0);
  Expect(!sets.at(0).enabled);
}

// jscpd:ignore-start (two handlers that record what they hear)
void TestASlidThatChangesTheValueCallsTheHandlerOnce() {
  Harness harness;
  Slider &slider = SliderIn(harness, 0, 100, 10);
  std::vector<int> heard;
  slider.OnChanged([&slider, &heard](int value) {
    heard.push_back(value);
    Expect(slider.Value() == value);
  });

  Expect(harness.Run({Messages(app::Slid{1, kNode, 1, 40}),
                      Messages(app::Slid{1, kNode, 2, 40}),
                      Messages(app::Slid{1, kNode, 3, 10})}) == 1);

  Expect(heard == (std::vector<int>{40, 10}));
  // Nothing of the worker's moves is sent back.
  Expect(SentOf<app::SetSlider>(harness.Platform()).size() == 1);
}

void TestOnlyTheLastSlidThatWaitsIsHandledAndItsSerialIsSeen() {
  Harness harness;
  Slider &slider = SliderIn(harness, 0, 100, 10);
  std::vector<int> heard;
  slider.OnChanged([&slider, &heard](int value) {
    heard.push_back(value);
    Expect(slider.SetValue(value + 1).has_value());
  });

  Expect(harness.Run(
             {Messages(app::Slid{1, kNode, 1, 20}, app::Slid{1, kNode, 2, 30},
                       app::Slid{1, kNode, 3, 40})}) == 1);

  Expect(heard == std::vector<int>{40});
  const auto sets = SentOf<app::SetSlider>(harness.Platform());
  Expect(sets.size() == 2);
  Expect(sets.at(1).value == 41 && sets.at(1).seen == 3);
}
// jscpd:ignore-end

void TestASlidToTheValueTheAppSetCallsNoHandler() {
  Harness harness;
  Slider &slider = SliderIn(harness, 0, 100, 10);
  Expect(slider.SetValue(60).has_value());
  int calls = 0;
  slider.OnChanged([&calls](int) { ++calls; });

  Expect(harness.Run({Messages(app::Slid{1, kNode, 5, 60})}) == 1);

  Expect(calls == 0);
  Expect(slider.Value() == 60);
}

void TestAWindowTakes32SlidersAndRefusesTheThirtyThird() {
  Harness harness;
  Box &box = ContentOf<Box>(harness);
  Slider *first = nullptr;
  for (int at = 0; at < 32; ++at) {
    auto added = box.Add(Slider::Make(0, 10, 0).value());
    Expect(added.has_value());
    first = first == nullptr ? &added->get() : first;
  }
  Expect(Is(box.Add(Slider::Make(0, 10, 0).value()), Error::kTooManySliders));
  // A slider that leaves makes room.
  Expect(box.Remove(*first) != nullptr);
  Expect(box.Add(Slider::Make(0, 10, 0).value()).has_value());
}

void TestAPointerAreaIsATrackedRegionAndHearsADrag() {
  Harness harness;
  PointerArea &area = ContentOf<PointerArea>(harness);
  std::vector<PointerEvent> events;
  area.OnPointer([&events](const PointerEvent &e) { events.push_back(e); });

  Expect(harness.Run({Messages(
             app::Pointer{1, kNode, app::PointerKind::kPress,
                          app::PointerButton::kLeft, 5, -3, false},
             app::Pointer{1, kNode, app::PointerKind::kMotion,
                          app::PointerButton::kLeft, 900, 7, true},
             app::Pointer{1, kNode, app::PointerKind::kRelease,
                          app::PointerButton::kRight, -1, 0, false})}) == 1);

  const auto set = LastFor<app::SetRegion>(harness.Platform(), kNode);
  Expect(set.track);
  Expect(events.size() == 3);
  Expect(events.at(0).kind == PointerKind::kPress &&
         events.at(0).button == PointerButton::kLeft &&
         events.at(0).place.x == 5 && events.at(0).place.y == -3 &&
         !events.at(0).shift);
  Expect(events.at(1).kind == PointerKind::kMotion &&
         events.at(1).place.x == 900 && events.at(1).shift);
  Expect(events.at(2).kind == PointerKind::kRelease &&
         events.at(2).button == PointerButton::kRight);
}

void TestAScrollViewKeepsItsCenterOnlyWhenAsked() {
  Harness harness;
  ScrollView &view = ContentOf<ScrollView>(harness);
  Expect(view.SetKeepsCenter(true).has_value());

  Expect(harness.Run() == 1);

  Expect(LastFor<app::SetScroll>(harness.Platform(), kNode).keep_center);
}

void TestAScrollViewKeepsNoCenterByDefault() {
  Harness harness;
  [[maybe_unused]] const ScrollView &view = ContentOf<ScrollView>(harness);

  Expect(harness.Run() == 1);

  Expect(!LastFor<app::SetScroll>(harness.Platform(), kNode).keep_center);
}

void TestPlacesAndSizesReach32768Units() {
  Harness harness;
  Box &box = ContentOf<Box>(harness);
  Expect(box.SetPosition(32768, 32768).has_value());
  Expect(box.SetWidth(Length::Units(32768)).has_value());
  Expect(box.SetHeight(Length::Units(32768)).has_value());
  Expect(box.SetMinSize({32768, 32768}).has_value());
  Expect(Is(box.SetWidth(Length::Units(32769)), Error::kOutOfRange));

  Expect(harness.Run() == 1);

  const auto set = LastFor<app::SetBox>(harness.Platform(), kNode);
  Expect(set.item.x == 32768 && set.item.width == 32768 &&
         set.item.min_height == 32768);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)

int main() {
  TestASliderIsASliderNodeOf160By24Units();
  TestARangeOfTheWrongOrderOrSizeIsRefused();
  TestARefusedSetRangeChangesAndSendsNothing();
  TestASlidThatChangesTheValueCallsTheHandlerOnce();
  TestOnlyTheLastSlidThatWaitsIsHandledAndItsSerialIsSeen();
  TestASlidToTheValueTheAppSetCallsNoHandler();
  TestAWindowTakes32SlidersAndRefusesTheThirtyThird();
  TestAPointerAreaIsATrackedRegionAndHearsADrag();
  TestAScrollViewKeepsItsCenterOnlyWhenAsked();
  TestAScrollViewKeepsNoCenterByDefault();
  TestPlacesAndSizesReach32768Units();
  return check_status();
}
