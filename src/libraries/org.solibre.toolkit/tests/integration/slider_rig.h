// A slider in a window of a real worker's, over the loopback, which the tests
// of what the worker draws and forwards of a slider start from.
#ifndef TESTS_ORG_SOLIBRE_TOOLKIT_INTEGRATION_SLIDER_RIG_H_
#define TESTS_ORG_SOLIBRE_TOOLKIT_INTEGRATION_SLIDER_RIG_H_

#include <cmath>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../services/org.solibre.display/tests/render/reference.h"
#include "../app_rig.h"
#include "../loopback_platform.h"
#include "api/core_access.h"
#include "core/layout.h"
#include "drawing/geometry.h"
#include "drawing/roles.h"
#include "drawing/theme.h"
#include "protocol/worker.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/slider.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/widget.h"

// The numbers are sizes, in units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes)
namespace solibre::toolkit::testing {

inline constexpr std::uint32_t kWindow = 1;
inline constexpr display::SizeD kWindowSize{.width = 400, .height = 400};

/// A column in a window of the worker's, at `scale`, over which a case places
/// what it tests.
struct Rig : JoinedRig {
  explicit Rig(double scale = 1)
      // jscpd:ignore-start (each case's rig joins a window of its own to a
      // worker's screen)
      : JoinedRig(StageOptions{.scale = scale,
                               .desktop = false,
                               .bundle = "",
                               .screen_width = 1280,
                               .screen_height = 720}) {
    Loop().WhenIdle([this] { return Worker().Settle(); });
    Worker().KeepFrames();
    auto window = joined.application.CreateWindow(
        "Pointer", {.width = static_cast<int>(kWindowSize.width),
                    .height = static_cast<int>(kWindowSize.height)});
    solibre::testing::Expect(window.has_value());
    // jscpd:ignore-end
    auto content = window->get().SetContent(std::make_unique<Column>());
    solibre::testing::Expect(content.has_value());
    root = &content->get();
  }

  // A filled box of 100 by 50 units.
  static std::unique_ptr<Box> Block() {
    auto block = std::make_unique<Box>();
    solibre::testing::Expect(block->SetWidth(Length::Units(100)).has_value());
    solibre::testing::Expect(block->SetHeight(Length::Units(50)).has_value());
    solibre::testing::Expect(block->SetFill("card.fill").has_value());
    return block;
  }

  // The worker's layout of what the app last sent, in a window of `size`.
  [[nodiscard]] display::Layout Layout(display::SizeD size = kWindowSize) {
    return Worker().Laid(Loop().Mirror().Committed(kWindow)->tree, size);
  }

  // The box of `widget` in the worker's layout of what the app last sent.
  [[nodiscard]] display::RectF BoxOfWidget(const Widget &widget) {
    return BoxOf(Layout(), detail::CoreAccess::StateOf(widget).Id());
  }

  // The worker's `kind` of the left button at the middle of `widget`.
  void Send(display::protocol::worker::PointerKind kind, const Widget &widget) {
    namespace worker_if = display::protocol::worker;
    worker_if::Pointer pointer = At(kind, BoxOfWidget(widget), kWindow);
    if (kind == worker_if::PointerKind::kMotion) {
      pointer.button = worker_if::Button::kNone;
    }
    solibre::testing::Expect(Worker().Core().OnCore(pointer).has_value());
  }

  void Press(const Widget &widget) {
    Send(display::protocol::worker::PointerKind::kPress, widget);
    Send(display::protocol::worker::PointerKind::kRelease, widget);
  }

  Column *root = nullptr;
};

/// A slider of 0 to 100 in the column, at the size the app gives it.
inline Slider &SliderIn(const Rig &rig, double value,
                        Orientation orientation = Orientation::kHorizontal) {
  solibre::testing::Expect(rig.root->SetAlign(Align::kStart).has_value());
  auto made = Slider::Make(0, 100, value, orientation);
  solibre::testing::Expect(made.has_value());
  auto added = rig.root->Add(std::move(*made));
  solibre::testing::Expect(added.has_value());
  return added->get();
}

/// The boxes of a slider's parts in the worker's layout.
struct SliderBoxes {
  display::RectF slider;
  display::RectF filled;
  display::RectF knob;
};

inline SliderBoxes BoxesOf(Rig &rig, const Slider &slider,
                           bool vertical = false) {
  const auto layout = rig.Layout();
  const auto &lines = detail::CoreAccess::StateOf(slider).Children();
  // The marks' line, if any, comes after the track's and the knob's.
  solibre::testing::Expect(lines.size() >= 2);
  const auto &bars = lines.at(0)->Children();
  const auto &row = lines.at(1)->Children();
  solibre::testing::Expect(bars.size() == 2 && row.size() == 3);
  return {.slider = BoxOf(layout, detail::CoreAccess::StateOf(slider).Id()),
          .filled = BoxOf(layout, bars.at(vertical ? 1 : 0)->Id()),
          .knob = BoxOf(layout, row.at(1)->Id())};
}

/// The frame's color at the middle of `box`, without its alpha, at scale 1.
inline std::uint32_t ColorAt(Rig &rig, const display::RectF &box) {
  return rig.Worker().Frame(kWindow).At(
             static_cast<int>(box.x + (box.width / 2)),
             static_cast<int>(box.y + (box.height / 2))) &
         0xffffffU;
}

inline std::uint32_t ThemeColor(Rig &rig, display::ColourRole role) {
  const auto color =
      display::Resolve(rig.Worker().ThemeOf(), display::Variant::kLight)
          .At(role);
  return display::testing::Rgb(color.red, color.green, color.blue);
}

}  // namespace solibre::toolkit::testing
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes)

#endif  // TESTS_ORG_SOLIBRE_TOOLKIT_INTEGRATION_SLIDER_RIG_H_
