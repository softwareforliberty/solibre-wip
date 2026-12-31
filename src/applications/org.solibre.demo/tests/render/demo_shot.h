// Covers: toolkit-showcase R43, R44
//
// A run of the demo over the whole scene worker, for the tests that take its
// reference images and its boxes: a page shown, the window of a size, steps
// done when the worker and the toolkit are idle, and the nodes the app made
// found by what they say.
#ifndef TESTS_ORG_SOLIBRE_DEMO_RENDER_DEMO_SHOT_H_
#define TESTS_ORG_SOLIBRE_DEMO_RENDER_DEMO_SHOT_H_

// jscpd:ignore-start (each header names what it uses)
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <utility>
#include <variant>

#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "core/layout.h"
#include "demo_joined.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "protocol/app.h"
#include "protocol/worker.h"
// jscpd:ignore-end

// The numbers are sizes in units and the spec's pages.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::demo::testing {

inline constexpr display::SizeD kWindowSize{.width = 900, .height = 640};
// The split view that holds the sidebar and the pages: the window's content,
// which asks the worker for its size.
inline constexpr std::uint32_t kSplit = 1;
inline constexpr std::size_t kText = 0;
inline constexpr std::size_t kControls = 1;
inline constexpr std::size_t kCollections = 2;
inline constexpr std::size_t kIcons = 3;
inline constexpr std::size_t kWindowPartsPage = 5;
inline constexpr std::size_t kWindowsPage = 6;
inline constexpr std::size_t kBehavior = 7;

// A run of the demo: the page shown, the window resized to a size, and the
// steps of a test, each when the worker and the toolkit have nothing more to
// say.
class Case {
 public:
  explicit Case(double scale = 1, std::size_t page = kText,
                display::SizeD size = kWindowSize)
      : joined_(scale), size_(size) {
    joined_.stage.KeepFrames();
    // The core gives back each frame's buffer, so the worker goes on drawing.
    // A focused window's progress bar never stops, so the time the core lets
    // pass has an end: a minute of it.
    joined_.loop->WhenIdle([this] {
      constexpr std::int64_t kEnd = 60000000;
      return joined_.stage.Output().Now() < kEnd && joined_.stage.Settle();
    });
    solibre::testing::Expect(joined_.window->ShowPage(page).has_value());
    Nudge();
    Step([this, size] {
      const auto width = static_cast<std::int32_t>(size.width);
      const auto height = static_cast<std::int32_t>(size.height);
      solibre::testing::Expect(
          joined_.stage.Core()
              .OnCore(display::protocol::worker::Resize{
                  .window = kWindow, .width = width, .height = height})
              .has_value());
      // The worker tells the app how wide the split view is, which the
      // sidebar's auto mode follows.
      joined_.stage.Output().ToApp(display::protocol::app::BoxSized{
          .window = kWindow, .node = kSplit, .width = width, .height = height});
    });
  }

  // Adds what the test does when the worker and the toolkit are idle, and
  // after it the frames that draw its effect.
  void Step(std::function<void()> step) {
    joined_.loop->Then(std::move(step));
    Nudge();
  }

  // Runs until nothing is left to do, with no message rejected.
  void Finish() {
    solibre::testing::Expect(joined_.Run() == 1);
    solibre::testing::Expect(joined_.loop->Rejected().empty());
  }

  // Gives the window the keyboard focus, which a pop-up's owner needs.
  void Focus() {
    Step([this] {
      solibre::testing::Expect(joined_.stage.Core()
                                   .OnCore(display::protocol::worker::Focus{
                                       .window = kWindow, .focused = true})
                                   .has_value());
    });
  }

  // Lets time pass, a second a time, with the frames it asks for.
  void Wait(std::int64_t microseconds) {
    Step([this, microseconds] {
      joined_.stage.Output().Advance(microseconds);
      joined_.stage.Core().OnTime();
    });
  }

  [[nodiscard]] DemoJoined &Joined() { return joined_; }
  [[nodiscard]] const toolkit::testing::Loopback &Loop() const {
    return *joined_.loop;
  }

  // The window's layout as the worker lays out its tree now.
  [[nodiscard]] display::Layout Laid() {
    return joined_.stage.Laid(joined_.loop->Mirror().Committed(kWindow)->tree,
                              size_);
  }

  // The box of the node, in units of the window.
  [[nodiscard]] display::RectF Box(std::uint32_t node) {
    return toolkit::testing::BoxOf(Laid(), node);
  }

  // The window's tree drawn whole, in the window's size.
  [[nodiscard]] display::testing::Image Tree(display::Variant variant) {
    return joined_.stage.Drawn(joined_.loop->Mirror().Committed(kWindow)->tree,
                               size_, variant);
  }

  // A window as the worker drew it last.
  [[nodiscard]] display::testing::Image Frame(std::uint32_t window) {
    return joined_.stage.Frame(window);
  }

 private:
  // Two frames' time passes, a step each: the first lays the tree out and
  // draws it, which makes the box sizes due, and the second sends them.
  void Nudge() {
    constexpr std::int64_t kFrame = 100000;
    for (int frame = 0; frame < 2; ++frame) {
      joined_.loop->Then([this] {
        joined_.stage.Output().Advance(kFrame);
        joined_.stage.Core().OnTime();
      });
    }
  }

  DemoJoined joined_;
  display::SizeD size_;
};

// The box of `node` in the window: a layout places a node from the top left of
// the scroll view or list that holds it, each of which is at its top here.
inline display::RectF InWindow(Case &shot, std::uint32_t node) {
  const display::Layout layout = shot.Laid();
  const std::span<const display::Placement> entries = layout.Entries();
  const auto found = std::ranges::find(entries, node, &display::Placement::id);
  solibre::testing::Expect(found != entries.end());
  if (found == entries.end()) {
    return {};
  }
  display::RectF box = found->box;
  for (std::size_t above = found->parent; above != 0;
       above = entries[above].parent) {
    if (entries[above].content) {
      box.x += entries[above].box.x;
      box.y += entries[above].box.y;
    }
  }
  return box;
}

// The node of the last button the app set with `label`; 0 when none.
inline std::uint32_t ButtonLabelled(const toolkit::testing::Loopback &loop,
                                    const std::string &label) {
  std::uint32_t node = 0;
  for (const auto &message : loop.Sent()) {
    if (const auto *set =
            std::get_if<display::protocol::app::SetButton>(&message);
        set && (set->item.label == label)) {
      node = set->node;
    }
  }
  return node;
}

// The node of the last button of the compact strip with `title` as its
// tooltip, the strip's buttons having no label; 0 when none.
inline std::uint32_t StripButton(const toolkit::testing::Loopback &loop,
                                 const std::string &title) {
  std::uint32_t node = 0;
  for (const auto &message : loop.Sent()) {
    if (const auto *set =
            std::get_if<display::protocol::app::SetTooltip>(&message);
        set && (set->text == title)) {
      node = set->node;
    }
  }
  return node;
}

// The node of the last field set with the placeholder; 0 when none.
inline std::uint32_t LastField(const toolkit::testing::Loopback &loop,
                               const std::string &placeholder) {
  std::uint32_t node = 0;
  for (const auto &message : loop.Sent()) {
    if (const auto *set =
            std::get_if<display::protocol::app::SetField>(&message);
        set && (set->placeholder == placeholder && set->node > node)) {
      node = set->node;
    }
  }
  return node;
}

// A click on the button labelled `label`, which the sidebar made.
inline void ClickRow(Case &shot, const std::string &label) {
  const std::uint32_t row = ButtonLabelled(shot.Loop(), label);
  solibre::testing::Expect(row != 0, label);
  const display::RectF box = shot.Box(row);
  solibre::testing::Expect(box.width > 0 && box.height > 0, label);
  toolkit::testing::Click(shot.Joined().stage, box);
}

// The click of the button labelled `label` as the worker reports it: a page's
// button may lie below the window's edge, where no pointer can reach it.
inline void PressButton(Case &shot, const std::string &label) {
  const std::uint32_t button = ButtonLabelled(shot.Loop(), label);
  solibre::testing::Expect(button != 0, label);
  shot.Joined().stage.Output().ToApp(display::protocol::app::Region{
      .window = kWindow,
      .region = button,
      .kind = display::protocol::app::RegionKind::kClicked,
      .count = 1});
}

// A click on the compact strip's button for the page `title`.
inline void ClickStrip(Case &shot, const std::string &title) {
  const std::uint32_t button = StripButton(shot.Loop(), title);
  solibre::testing::Expect(button != 0, title);
  const display::RectF box = shot.Box(button);
  solibre::testing::Expect(box.width > 0 && box.height > 0, title);
  toolkit::testing::Click(shot.Joined().stage, box);
}

}  // namespace solibre::demo::testing
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

#endif  // TESTS_ORG_SOLIBRE_DEMO_RENDER_DEMO_SHOT_H_
