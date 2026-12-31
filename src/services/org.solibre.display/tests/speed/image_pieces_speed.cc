// The audit's measurement of a large image in a two-way view (canvas-slider
// Q2): a view of 1,280 x 800 units at scale 1 over 256 image pieces of
// 256 x 256 pixels, shown at 100% and at 800%, drawn through the worker's core
// as the worker drives it, every frame rasterized. Each of 200 frames is
// scrolled both ways and timed from the scroll to the frame drawn. After each,
// untimed, the frame is checked to have moved.
//
// Each run is a fresh rig and its figure the p95 of its frames; the figure
// reported for each zoom is the fastest of five runs after a warm-up, printed
// with its target and limit, and one over its limit fails the run.
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

#include "../display-worker/core/placed.h"
#include "../display-worker/core/shown_text.h"
#include "../drawing/fixtures.h"
#include "../render/reference.h"
#include "../text/font_files.h"
#include "core/scene_tree.h"
#include "core/window_scene.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "render/cpu_renderer.h"
#include "scene/text_layout.h"
#include "speed_support.h"
#include "text/fonts.h"
#include "text/unicode.h"

// The sizes and the target are the spec's Q2.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
namespace speed = solibre::display::testing::speed;
namespace worker_if = solibre::display::protocol::worker;
using solibre::display::testing::Added;
using solibre::display::testing::Image;
using solibre::display::testing::MemoryFonts;
using solibre::display::testing::Placed;
using speed::Check;
using speed::Clock;
using speed::Milliseconds;

constexpr std::uint32_t kWindow = 1;
constexpr std::uint32_t kView = 1;
constexpr std::uint32_t kBox = 2;
constexpr std::uint32_t kFirstPiece = 3;
constexpr int kViewWidth = 1280;
constexpr int kViewHeight = 800;
// The image is 16 pieces each way, of 256 pixels each way.
constexpr int kAcross = 16;
constexpr int kPiece = 256;
constexpr std::size_t kFrames = 200;
// The units each frame scrolls, across and down.
constexpr int kStep = 10;
// The worker's sub-units in a unit, which its pointer places and scrolls are
// in.
constexpr int kSubUnits = 256;
constexpr std::int64_t kFrameMicros = 16667;

// The target, from Q2.
constexpr double kImagePiecesTargetMs = 16.7;

// The pixels of the piece at `column`, `row`, each telling its place in the
// image, so that a scroll shows.
solibre::display::SurfacePixels PiecePixels(int column, int row) {
  std::vector<std::uint32_t> pixels;
  pixels.reserve(std::size_t{kPiece} * kPiece);
  for (int y = 0; y < kPiece; ++y) {
    for (int x = 0; x < kPiece; ++x) {
      const auto across = static_cast<std::uint32_t>((column * kPiece) + x);
      const auto down = static_cast<std::uint32_t>((row * kPiece) + y);
      pixels.push_back(0xFF000000U | ((across & 0xFFU) << 16U) |
                       ((down & 0xFFU) << 8U) |
                       static_cast<std::uint32_t>((row * kAcross) + column));
    }
  }
  return std::make_shared<const std::vector<std::uint32_t>>(std::move(pixels));
}

// jscpd:ignore-start (the core's fonts and layouter are set up as
// text_area_speed.cc's rig sets them up: to be moved to a header both include)
// The shipped theme's fonts, read from the vendored files.
solibre::display::Fonts LoadFonts(const solibre::display::Theme &theme,
                                  MemoryFonts &files) {
  auto fonts = solibre::display::Fonts::Load(theme, 1, files);
  Check(fonts.has_value());
  return *std::move(fonts);
}

// The worker's core around the view of the pieces, each shown `zoom` units a
// pixel, driven as the worker drives it.
class Rig {
 public:
  explicit Rig(int zoom)
      : trees_(1),
        theme_(solibre::display::testing::ShippedTheme()),
        files_(MemoryFonts::Vendored(theme_)),
        fonts_(LoadFonts(theme_, files_)),
        layouter_(fonts_, unicode_, 1),
        styling_{.theme = &theme_, .text = &layouter_, .unicode = &unicode_} {
    // jscpd:ignore-end
    Check(trees_
              .Apply(app::CreateWindow{.window = kWindow,
                                       .title = "t",
                                       .width = kViewWidth,
                                       .height = kViewHeight,
                                       .min_width = 64,
                                       .min_height = 64,
                                       .resizable = false})
              .has_value());
    AddView(zoom);
    scene_ = solibre::display::testing::ShownFocused(trees_, kWindow, now_,
                                                     styling_);
    scene_->OnPointer({.window = kWindow,
                       .kind = worker_if::PointerKind::kMotion,
                       .button = worker_if::Button::kNone,
                       .x = kViewWidth / 2 * kSubUnits,
                       .y = kViewHeight / 2 * kSubUnits,
                       .time = 0},
                      now_, styling_);
    Show();
  }

  // Scrolls both ways and draws the frame; gives the time that took.
  Clock::duration Scroll() {
    const auto begin = Clock::now();
    now_ += kFrameMicros;
    scene_->OnScroll({.window = kWindow,
                      .source = worker_if::ScrollSource::kContinuous,
                      .dx = kStep * kSubUnits,
                      .dy = kStep * kSubUnits,
                      .stop = false},
                     now_);
    Show();
    return Clock::now() - begin;
  }

  // The color at the middle of the window, without its alpha.
  [[nodiscard]] std::uint32_t Middle() const {
    return image_.At(kViewWidth / 2, kViewHeight / 2) & 0xFFFFFFU;
  }

 private:
  // Adds the two-way view, its box and the pieces in it.
  void AddView(int zoom) {
    const int size = kPiece * zoom;
    Check(trees_.Apply(Added(kView, app::NodeKind::kScroll)).has_value());
    auto view = Placed<app::SetScroll>(kView, 0, 0, kViewWidth, kViewHeight);
    view.axes = app::ScrollAxes::kBoth;
    Check(trees_.Apply(view).has_value());
    Check(trees_.Apply(Added(kBox, app::NodeKind::kBox, kView)).has_value());
    Check(trees_
              .Apply(Placed<app::SetBox>(kBox, 0, 0, size * kAcross,
                                         size * kAcross))
              .has_value());
    for (int index = 0; index < kAcross * kAcross; ++index) {
      const int column = index % kAcross;
      const int row = index / kAcross;
      const std::uint32_t node =
          kFirstPiece + static_cast<std::uint32_t>(index);
      Check(
          trees_.Apply(Added(node, app::NodeKind::kSurface, kBox)).has_value());
      auto piece =
          Placed<app::SetSurface>(node, column * size, row * size, size, size);
      piece.pixels.bytes = std::uint64_t{kPiece} * kPiece * 4;
      piece.pixel_width = kPiece;
      piece.pixel_height = kPiece;
      piece.stride = kPiece * 4;
      Check(
          trees_.Apply(std::move(piece), PiecePixels(column, row)).has_value());
    }
  }

  // Makes the frame and draws what it damaged.
  void Show() {
    const solibre::display::Region damage = scene_->Frame(now_, styling_);
    solibre::display::DrawList list;
    scene_->Draw(list, damage);
    solibre::display::PixelTarget target = image_.Target();
    renderer_.Render(list, damage, target);
  }

  // jscpd:ignore-start (the members that set up names, in the same order)
  solibre::display::SceneTrees trees_;
  solibre::display::Theme theme_;
  MemoryFonts files_;
  solibre::display::Fonts fonts_;
  solibre::display::Unicode unicode_;
  solibre::display::TextLayouter layouter_;
  solibre::display::Styling styling_;
  solibre::display::CpuRenderer renderer_;
  // jscpd:ignore-end
  // The window at scale 1: its view fills it.
  Image image_{kViewWidth, kViewHeight, 0};
  std::unique_ptr<solibre::display::WindowScene> scene_;
  std::int64_t now_ = 1000;
};

// The p95 of a fresh rig's scrolled frames at `zoom`.
double RunOnce(int zoom) {
  Rig rig(zoom);
  std::vector<double> frames;
  std::uint32_t shown = rig.Middle();
  for (std::size_t i = 0; i < kFrames; ++i) {
    frames.push_back(Milliseconds(rig.Scroll()));
    Check(rig.Middle() != shown);
    shown = rig.Middle();
  }
  return speed::P95(frames);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  struct Zoom {
    std::string_view figure;
    int units;
  };
  constexpr std::array<Zoom, 2> kZooms{
      {{.figure = "scrolled frame p95 at 100%", .units = 1},
       {.figure = "scrolled frame p95 at 800%", .units = 8}}};
  bool failed = false;
  for (const Zoom &zoom : kZooms) {
    const speed::RepeatedTiming timing =
        speed::Repeat([&zoom] { return RunOnce(zoom.units); });
    speed::ReportRuns("image-pieces-speed", zoom.figure, timing);
    failed |= speed::ReportFigure("image-pieces-speed", zoom.figure,
                                  timing.Value(), kImagePiecesTargetMs);
  }
  return failed ? 1 : 0;
}
