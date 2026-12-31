// Covers: canvas-slider R21, R23, R25, R26
//
// A two-way view of 4,096 by 4,096 pixels shown as 256 image pieces of 256 by
// 256, through the public API and the whole worker: zoomed through 100, 200,
// 400 and 800% about its center with no refused call and no pixels sent
// again, and scrolled both ways while the app has no turn.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../loopback_platform.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/image.h"
#include "solibre/toolkit/scroll_view.h"
#include "solibre/toolkit/types.h"

// The numbers are the spec's: 16 by 16 pieces of 256, and its zooms.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
namespace worker_if = solibre::display::protocol::worker;
using solibre::testing::Expect;
using solibre::toolkit::Box;
using solibre::toolkit::Image;
using solibre::toolkit::Length;
using solibre::toolkit::ScrollAxes;
using solibre::toolkit::ScrollView;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::Sent;
using solibre::toolkit::testing::StageOptions;

constexpr int kPieces = 16;
constexpr int kPieceSide = 256;
constexpr std::uint32_t kWindow = 1;

// The color of the piece in `column` and `row`, which tells the pieces apart.
constexpr std::uint32_t ColorOf(int column, int row) {
  return (static_cast<std::uint32_t>((column * 16) + 8) << 16) |
         (static_cast<std::uint32_t>((row * 16) + 8) << 8) | 0x80U;
}

// A window of 400 by 300 whose content is a two-way view, which keeps its
// center, of a box holding the pieces.
struct Rig : JoinedRig {
  Rig()
      : JoinedRig(StageOptions{.scale = 1,
                               .desktop = false,
                               .bundle = "",
                               .screen_width = 1280,
                               .screen_height = 720}) {
    Worker().KeepFrames();
    Loop().WhenIdle([this] { return Worker().Settle(); });
    auto window =
        joined.application.CreateWindow("Zoom", {.width = 400, .height = 300});
    Expect(window.has_value());
    auto content = window->get().SetContent(std::make_unique<ScrollView>());
    Expect(content.has_value());
    Expect(content->get().SetAxes(ScrollAxes::kBoth).has_value());
    Expect(content->get().SetKeepsCenter(true).has_value());
    auto box = content->get().SetContent(std::make_unique<Box>());
    Expect(box.has_value());
    board = &box->get();
    AddPieces();
    Zoom(1);
  }

  void AddPieces() {
    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(kPieceSide) *
                                      kPieceSide);
    for (int row = 0; row < kPieces; ++row) {
      for (int column = 0; column < kPieces; ++column) {
        auto piece = board->Add(std::make_unique<Image>(joined.application));
        Expect(piece.has_value());
        std::ranges::fill(pixels, ColorOf(column, row));
        Expect(
            piece->get().SetPixels(pixels, kPieceSide, kPieceSide).has_value());
        pieces.push_back(&piece->get());
      }
    }
  }

  // Shows each pixel `times` units wide and high.
  void Zoom(int times) {
    const int side = kPieceSide * times;
    Expect(board->SetWidth(Length::Units(side * kPieces)).has_value());
    Expect(board->SetHeight(Length::Units(side * kPieces)).has_value());
    for (std::size_t i = 0; i < pieces.size(); ++i) {
      const int column = static_cast<int>(i) % kPieces;
      const int row = static_cast<int>(i) / kPieces;
      Image &piece = *pieces.at(i);
      Expect(piece.SetPosition(column * side, row * side).has_value());
      Expect(piece.SetWidth(Length::Units(side)).has_value());
      Expect(piece.SetHeight(Length::Units(side)).has_value());
    }
  }

  // A scroll of `dx` and `dy` units with the pointer at the window's middle,
  // given to the worker and drawn without a turn of the app.
  void ScrollWithoutTheApp(int dx, int dy) {
    Expect(
        Worker()
            .Core()
            .OnCore(worker_if::Pointer{.window = kWindow,
                                       .kind = worker_if::PointerKind::kMotion,
                                       .button = worker_if::Button::kLeft,
                                       .x = 200 * 256,
                                       .y = 150 * 256,
                                       .time = 0})
            .has_value());
    Expect(Worker()
               .Core()
               .OnCore(worker_if::Scroll{
                   .window = kWindow,
                   .source = worker_if::ScrollSource::kContinuous,
                   .dx = dx * 256,
                   .dy = dy * 256,
                   .stop = false})
               .has_value());
    while (Worker().Settle()) {
    }
  }

  // The color the window shows at (`x`, `y`).
  std::uint32_t Shown(int x, int y) {
    return Worker().Frame(kWindow).At(x, y) & 0xFFFFFFU;
  }

  // The pieces' surfaces the app sent with their pixels.
  [[nodiscard]] std::ptrdiff_t SentWithPixels() const {
    const auto surfaces = Sent<app::SetSurfaceOut>(*this);
    return std::ranges::count_if(surfaces,
                                 [](const app::SetSurfaceOut &surface) {
                                   return surface.pixels.bytes != 0;
                                 });
  }

  // Zooms to `times` in a turn of the app, then runs `after`.
  void ZoomThen(int times, std::function<void()> after) {
    Loop().Then([this, times] {
      joined.application.Post([this, times] { Zoom(times); });
    });
    Loop().Then(std::move(after));
  }

  // What the rig made.
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  Box *board = nullptr;
  std::vector<Image *> pieces;
  // NOLINTEND(misc-non-private-member-variables-in-classes)
};

void TestAZoomedImageInPiecesKeepsItsCenterAndScrollsWithoutTheApp() {
  Rig rig;
  rig.Loop().Then([&rig] {
    Expect(rig.Shown(10, 10) == ColorOf(0, 0));
    rig.ScrollWithoutTheApp(1000, 600);
    Expect(rig.Shown(10, 10) == ColorOf(3, 2));
    Expect(rig.Shown(200, 150) == ColorOf(4, 2));
  });
  // The view's center is over the pixel (1200, 750) at every zoom.
  for (const int times : {2, 4, 8}) {
    rig.ZoomThen(times, [&rig] {
      Expect(rig.Shown(200, 150) == ColorOf(4, 2));
      Expect(rig.Shown(10, 10) == ColorOf(4, 2));
    });
  }
  // At 800% it scrolls both ways, to the pixel (1712, 1262).
  rig.Loop().Then([&rig] {
    rig.ScrollWithoutTheApp(4096, 4096);
    Expect(rig.Shown(200, 150) == ColorOf(6, 4));
  });
  rig.ZoomThen(1, [&rig] { Expect(rig.Shown(200, 150) == ColorOf(6, 4)); });

  rig.RunWithNothingRejected();

  Expect(rig.SentWithPixels() == std::ptrdiff_t{kPieces} * kPieces);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAZoomedImageInPiecesKeepsItsCenterAndScrollsWithoutTheApp();
  return check_status();
}
