// Covers: scene-workers R26, R33; toolkit-demo R47, Limits
//
// A window's two buffer slots: which are free to draw into, what each must
// redraw, and what the core's `release` and a lost channel do.
#include "core/window_buffers.h"

#include <cstddef>
#include <optional>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "drawing/geometry.h"

// The numbers are the cases' sizes and buffer ids.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::BufferId;
using solibre::display::PixelRect;
using solibre::display::Region;
using solibre::display::WindowBuffers;
using solibre::testing::Expect;

constexpr PixelRect kSize{.x = 0, .y = 0, .width = 100, .height = 80};

// Both slots have a buffer, 11 and 12, and have held a frame, so nothing is
// damaged.
WindowBuffers Ready() {
  WindowBuffers buffers(kSize);
  buffers.Give(0, 11);
  buffers.Give(1, 12);
  buffers.Held(0);
  buffers.Held(1);
  buffers.ReleaseAll();
  return buffers;
}

void TestASlotWithNoBufferIsNeverPicked() {
  WindowBuffers buffers(kSize);
  Expect(!buffers.Pick().has_value());
  buffers.Give(1, 12);
  Expect(buffers.Pick() == std::optional<std::size_t>(1));
}

void TestEachSlotKeepsItsBuffersId() {
  WindowBuffers buffers(kSize);
  Expect(buffers.IdOf(0) == 0);
  buffers.Give(0, 11);
  buffers.Give(1, 12);
  Expect(buffers.IdOf(0) == 11);
  Expect(buffers.IdOf(1) == 12);
  Expect(buffers.Size() == kSize);
}

void TestANewBufferIsWhollyDamagedAndReleased() {
  WindowBuffers buffers = Ready();
  Expect(buffers.DamageOf(0).Empty());
  buffers.Give(0, 21);
  Expect(buffers.DamageOf(0).Covers(kSize));
  Expect(buffers.Pick() == std::optional<std::size_t>(0));
}

void TestASlotTheCoreHoldsIsNotPickedUntilItIsReleased() {
  WindowBuffers buffers = Ready();
  buffers.Held(0);
  Expect(buffers.Pick() == std::optional<std::size_t>(1));
  buffers.Held(1);
  Expect(!buffers.Pick().has_value());
  Expect(buffers.Release(11));
  Expect(buffers.Pick() == std::optional<std::size_t>(0));
}

void TestTheSlotThatHeldAFrameLongestAgoIsPickedWhenBothAreReleased() {
  WindowBuffers buffers = Ready();
  buffers.Held(1);
  Expect(buffers.Release(12));
  Expect(buffers.Pick() == std::optional<std::size_t>(0));
  buffers.Held(0);
  Expect(buffers.Release(11));
  Expect(buffers.Pick() == std::optional<std::size_t>(1));
}

void TestAReleaseOfABufferTheCoreDoesNotHoldChangesNothing() {
  WindowBuffers buffers = Ready();
  Expect(!buffers.Release(11));
  Expect(!buffers.Release(99));
  buffers.Held(0);
  Expect(buffers.Release(11));
  Expect(!buffers.Release(11));
}

void TestAChangeDamagesBothSlots() {
  WindowBuffers buffers = Ready();
  buffers.Damage(Region(PixelRect{.x = 10, .y = 10, .width = 5, .height = 5}));
  Expect(buffers.DamageOf(0).Covers(
      PixelRect{.x = 10, .y = 10, .width = 5, .height = 5}));
  Expect(buffers.DamageOf(1).Covers(
      PixelRect{.x = 10, .y = 10, .width = 5, .height = 5}));
  Expect(buffers.DamageOf(0).Area() == 25);
}

void TestASlotsDamageEndsWhenItIsDrawnAndSentAndTheOthersStays() {
  WindowBuffers buffers = Ready();
  buffers.Damage(Region(PixelRect{.x = 10, .y = 10, .width = 5, .height = 5}));
  buffers.Held(0);
  Expect(buffers.DamageOf(0).Empty());
  Expect(buffers.DamageOf(1).Area() == 25);
  // A later change reaches both again.
  buffers.Damage(Region(PixelRect{.x = 40, .y = 40, .width = 2, .height = 2}));
  Expect(buffers.DamageOf(0).Area() == 4);
  Expect(buffers.DamageOf(1).Area() == 29);
}

void TestReleasingEveryBufferFreesBothSlotsAndKeepsTheirDamage() {
  WindowBuffers buffers = Ready();
  buffers.Damage(Region(PixelRect{.x = 1, .y = 1, .width = 3, .height = 3}));
  buffers.Held(0);
  buffers.Held(1);
  Expect(!buffers.Pick().has_value());
  buffers.ReleaseAll();
  Expect(buffers.Pick().has_value());
  Expect(buffers.IdOf(0) == 11);
  Expect(buffers.IdOf(1) == 12);
  Expect(buffers.DamageOf(0).Empty());
}

// Covers: toolkit-demo R46: a moving window's frames are held 16 ms apart.
void TestAMovingWindowsFramesAreHeldSixteenMillisecondsApart() {
  WindowBuffers buffers(PixelRect{.x = 0, .y = 0, .width = 10, .height = 10});
  Expect(buffers.ReadyAt() == 0);
  buffers.Paced(5000000);
  Expect(buffers.ReadyAt() == 5016000);
  buffers.Paced(5016000);
  Expect(buffers.ReadyAt() == 5032000);
}

// Covers: toolkit-demo Limits: a resize gives the slots a new size, wholly
// damaged and with no buffer, and the buffers the core does not hold are given
// back to be closed at once.
void TestAResizeGivesBackTheReleasedBuffersAndEmptiesTheSlots() {
  WindowBuffers buffers = Ready();
  buffers.Held(1);
  const PixelRect bigger{.x = 0, .y = 0, .width = 150, .height = 90};
  const std::vector<BufferId> closed = buffers.Resize(bigger);
  Expect(closed == std::vector<BufferId>{11});
  Expect(buffers.Size() == bigger);
  Expect(buffers.IdOf(0) == 0 && buffers.IdOf(1) == 0);
  Expect(!buffers.Pick().has_value());
  buffers.Give(0, 21);
  Expect(buffers.DamageOf(0).Covers(bigger));
  Expect(buffers.Pick() == std::optional<std::size_t>(0));
}

// Covers: toolkit-demo Limits: a buffer the core holds is retired, and closed
// when the core releases it.
void TestARetiredBufferIsClosedWhenTheCoreReleasesIt() {
  WindowBuffers buffers = Ready();
  buffers.Held(1);
  static_cast<void>(
      buffers.Resize(PixelRect{.x = 0, .y = 0, .width = 150, .height = 90}));
  Expect(buffers.Retiring() == std::vector<BufferId>{12});
  Expect(!buffers.Release(12));
  Expect(buffers.Closed(12));
  Expect(!buffers.Closed(12));
  Expect(buffers.Retiring().empty());
  Expect(!buffers.Closed(99));
}

// Covers: toolkit-demo Limits: all of a window's buffers are closed when the
// core's channel ends or the window goes.
void TestAChannelsEndGivesBackTheRetiringBuffersToo() {
  WindowBuffers buffers = Ready();
  buffers.Held(0);
  buffers.Held(1);
  static_cast<void>(
      buffers.Resize(PixelRect{.x = 0, .y = 0, .width = 150, .height = 90}));
  Expect(buffers.Retiring().size() == 2);
  const std::vector<BufferId> closed = buffers.ReleaseAll();
  Expect(closed == (std::vector<BufferId>{11, 12}));
  Expect(buffers.Retiring().empty());
}

// Covers: toolkit-demo R46: a window's pace is kept through a resize.
void TestAResizeKeepsTheFramePace() {
  WindowBuffers buffers(PixelRect{.x = 0, .y = 0, .width = 10, .height = 10});
  buffers.Paced(5000000);
  static_cast<void>(
      buffers.Resize(PixelRect{.x = 0, .y = 0, .width = 20, .height = 20}));
  Expect(buffers.ReadyAt() == 5016000);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAResizeGivesBackTheReleasedBuffersAndEmptiesTheSlots();
  TestARetiredBufferIsClosedWhenTheCoreReleasesIt();
  TestAChannelsEndGivesBackTheRetiringBuffersToo();
  TestAResizeKeepsTheFramePace();
  TestASlotWithNoBufferIsNeverPicked();
  TestEachSlotKeepsItsBuffersId();
  TestANewBufferIsWhollyDamagedAndReleased();
  TestASlotTheCoreHoldsIsNotPickedUntilItIsReleased();
  TestTheSlotThatHeldAFrameLongestAgoIsPickedWhenBothAreReleased();
  TestAReleaseOfABufferTheCoreDoesNotHoldChangesNothing();
  TestAChangeDamagesBothSlots();
  TestAMovingWindowsFramesAreHeldSixteenMillisecondsApart();
  TestASlotsDamageEndsWhenItIsDrawnAndSentAndTheOthersStays();
  TestReleasingEveryBufferFreesBothSlotsAndKeepsTheirDamage();
  return check_status();
}
