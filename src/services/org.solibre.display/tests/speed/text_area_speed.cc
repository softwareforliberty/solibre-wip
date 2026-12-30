// The audit's measurement of a text area at the sizes text-editor Q3 names: a
// text area at scale 2, 640 units wide, holding 128 MiB of wrapped prose in
// paragraphs of at most 4 KiB but for a 1 MiB paragraph at its middle, and then
// 128 MiB of short lines. The text is in a sealed memfd that the worker maps,
// as it does, and the area is drawn in the shipped theme's mono font, shaped
// by HarfBuzz with the real Unicode edge, every frame rasterised. For each text
// it times, through the worker's core as the worker drives it, the first frame
// after the `set-area-text` (on the native `IsText` path and with the scalar
// path's check in its place), each of 200 `change-area-text` of a key typed at
// the text's middle (applied, committed, the caret revealed and the frame
// drawn), and the toolkit's copy applying each of those 200 typed keys.
// Each figure is the fastest of five runs after a warm-up, and is printed with
// its target and its limit; one over its limit fails the run.
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <print>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../display-worker/core/placed.h"
#include "../display-worker/core/shown_text.h"
#include "../drawing/fixtures.h"
#include "../render/reference.h"
#include "../text/font_files.h"
#include "core/area_copy.h"
#include "core/ports.h"
#include "core/scene_tree.h"
#include "core/typing_record.h"
#include "core/window_scene.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "protocol/app.h"
#include "render/cpu_renderer.h"
#include "scene/text_check.h"
#include "scene/text_layout.h"
#include "scene/text_rope.h"
#include "shared/sealed.h"
#include "solibre/toolkit/error.h"
#include "speed_support.h"
#include "text/fonts.h"
#include "text/unicode.h"

// The sizes and targets are the spec's Q3.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
namespace scene = solibre::display::scene;
namespace toolkit = solibre::toolkit::detail;
using Clock = std::chrono::steady_clock;
using solibre::display::testing::Added;
using solibre::display::testing::Image;
using solibre::display::testing::MemoryFonts;
using solibre::display::testing::Placed;

namespace speed = solibre::display::testing::speed;
using speed::Check;
using speed::kMiB;
using speed::Milliseconds;
using speed::P95;

constexpr std::size_t kTextBytes = 128 * kMiB;
constexpr std::size_t kLongParagraph = kMiB;
constexpr std::uint32_t kWindow = 1;
constexpr std::uint32_t kArea = 5;
constexpr int kWindowWidth = 700;
constexpr int kWindowHeight = 500;
constexpr int kAreaWidth = 640;
constexpr int kAreaHeight = 400;
constexpr int kAreaOrigin = 10;
constexpr double kScale = 2;
constexpr std::int64_t kMicrosPerStep = 1000;
constexpr std::size_t kKeys = 200;

// The targets, from Q3.
constexpr double kFirstFrameTargetMs = 100.0;
constexpr double kKeyTargetMs = 33.0;
constexpr double kApplyTargetMs = 1.0;
// The program's own: no spec states it (steadier-speed-checks R9).
constexpr double kRopeBuildTargetMs = 100.0;

// 128 MiB of prose in paragraphs of up to 4 KiB, but for 1 MiB at the middle.
std::string Prose() {
  return speed::Prose(kTextBytes, kLongParagraph,
                      (kTextBytes - kLongParagraph) / 2);
}

// 128 MiB of lines of 10 to 60 bytes.
std::string ShortLines() { return speed::ShortLines(kTextBytes); }

// `text` in a memfd sealed against writing and mapped read-only, as the worker
// maps a `set-area-text`'s memory; the heap copy is not kept.
solibre::display::MappedText Sealed(const std::string &text) {
  auto descriptor = solibre::display::SealText(text);
  Check(descriptor.has_value());
  auto mapping = solibre::display::MapSealed(
      descriptor->Get(), text.size(), solibre::display::Protection::kRead,
      solibre::display::kSealWrite);
  Check(mapping.has_value());
  // The mapping's bytes are the text's.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const std::string_view bytes(reinterpret_cast<const char *>(mapping->Data()),
                               mapping->Size());
  return {.keeper = std::make_shared<const solibre::display::Mapping>(
              *std::move(mapping)),
          .bytes = bytes};
}

// The shipped theme's fonts, read from the vendored files, at `scale`.
solibre::display::Fonts LoadFonts(const solibre::display::Theme &theme,
                                  MemoryFonts &files) {
  auto fonts = solibre::display::Fonts::Load(theme, kScale, files);
  Check(fonts.has_value());
  return *std::move(fonts);
}

// The worker's core around one text area, driven as the worker drives it, in
// the shipped theme's fonts with every frame rasterised.
class Rig {
 public:
  explicit Rig(solibre::display::MappedText text)
      : text_(std::move(text)),
        trees_(kScale),
        theme_(solibre::display::testing::ShippedTheme()),
        files_(MemoryFonts::Vendored(theme_)),
        fonts_(LoadFonts(theme_, files_)),
        layouter_(fonts_, unicode_, kScale),
        styling_{.theme = &theme_, .text = &layouter_, .unicode = &unicode_} {
    Check(trees_
              .Apply(app::CreateWindow{.window = kWindow,
                                       .title = "t",
                                       .width = kWindowWidth,
                                       .height = kWindowHeight,
                                       .min_width = 64,
                                       .min_height = 64,
                                       .resizable = false})
              .has_value());
    Check(trees_.Apply(Added(kArea, app::NodeKind::kTextArea)).has_value());
    auto area = Placed<app::SetTextArea>(kArea, kAreaOrigin, kAreaOrigin,
                                         kAreaWidth, kAreaHeight);
    area.font = "font.mono";
    area.colour = "text.body";
    area.item.enabled = true;
    Check(trees_.Apply(area).has_value());
    scene_ = solibre::display::testing::ShownFocused(trees_, kWindow, now_,
                                                     styling_);
  }

  // The `set-area-text` arrives: the worker checks the text, commits it and
  // shows the first frame. Gives the time that took.
  Clock::duration FirstFrame() {
    const auto begin = Clock::now();
    app::SetAreaText set;
    set.window = kWindow;
    set.node = kArea;
    set.serial = serial_;
    Show(std::move(set), text_);
    return Clock::now() - begin;
  }

  // The toolkit's `change-area-text` of one letter at byte `at` arrives, as
  // the toolkit sends it for a key: the worker applies it, commits, reveals
  // the caret and shows the frame. Gives the time that took. A move of the
  // caret by Super+Down or Super+Up is the toolkit's too, so it is no key of
  // the worker's to time.
  Clock::duration Type(std::size_t at) {
    const auto begin = Clock::now();
    app::ChangeAreaText change;
    change.window = kWindow;
    change.node = kArea;
    change.after = serial_;
    change.serial = ++serial_;
    change.start = at;
    change.end = at;
    change.text = "a";
    change.caret = at + 1;
    change.anchor = at + 1;
    now_ += kMicrosPerStep;
    Show(std::move(change), {});
    return Clock::now() - begin;
  }

 private:
  // The message arrives with the memory it names, if any (only a
  // `set-area-text` names the text; a change carries its letter), is committed,
  // and the frame is made and drawn.
  void Show(app::FromApp message, const solibre::display::MappedText &memory) {
    Check(trees_.Apply(message, {}, memory).has_value());
    const solibre::display::CommitResult result = trees_.Commit();
    const solibre::display::ChangedWindow none;
    scene_->OnCommit(trees_.Committed(kWindow)->tree,
                     result.changed.empty() ? none : result.changed.front(),
                     now_, styling_);
    Draw(scene_->Frame(now_, styling_));
  }

  // Draws the damaged part of the window and rasterises it.
  void Draw(const solibre::display::Region &damage) {
    solibre::display::DrawList list;
    scene_->Draw(list, damage);
    if (!image_) {
      const auto &content = scene_->Shown().content;
      image_.emplace(content.width, content.height, 0);
    }
    solibre::display::PixelTarget target = image_->Target();
    renderer_.Render(list, damage, target);
  }

  solibre::display::MappedText text_;
  std::uint32_t serial_ = 1;
  solibre::display::SceneTrees trees_;
  solibre::display::Theme theme_;
  MemoryFonts files_;
  solibre::display::Fonts fonts_;
  solibre::display::Unicode unicode_;
  solibre::display::TextLayouter layouter_;
  solibre::display::Styling styling_;
  solibre::display::CpuRenderer renderer_;
  std::optional<Image> image_;
  std::unique_ptr<solibre::display::WindowScene> scene_;
  std::int64_t now_ = 1000;
};

// Memory the toolkit's copy seals and maps, from the heap.
class HeapSealed final : public toolkit::SealedPixels {
 public:
  [[nodiscard]] int Descriptor() const override { return -1; }
};

class HeapMemory final : public toolkit::TextMemory {
 public:
  [[nodiscard]] std::expected<toolkit::SealedText, solibre::toolkit::Error>
  Seal(std::string_view text) override {
    const auto keeper = std::make_shared<const std::string>(text);
    return toolkit::SealedText{
        .memory = std::make_shared<const HeapSealed>(),
        .mapped = toolkit::MappedText{.keeper = keeper, .bytes = *keeper}};
  }
  [[nodiscard]] std::expected<toolkit::MappedText, solibre::toolkit::Error> Map(
      const app::Memfd & /*memfd*/) override {
    return std::unexpected(solibre::toolkit::Error::kNoMemory);
  }
};

// The text's middle, at the start of a line: the texts are ASCII, so every
// byte is a boundary.
std::size_t MiddleOf(std::string_view text) {
  const std::size_t line = text.find('\n', text.size() / 2);
  return line == std::string_view::npos ? text.size() / 2 : line + 1;
}

struct Figures {
  speed::RepeatedTiming first_native;
  double first_scalar = 0;
  double key_p95 = 0;
  double apply_p95 = 0;
};

// The time of `check` over `bytes`, repeated.
speed::RepeatedTiming TimeIsText(
    std::string_view bytes,
    const std::function<bool(std::string_view)> &check) {
  return speed::Repeat([&bytes, &check] {
    const auto begin = Clock::now();
    const bool holds = check(bytes);
    const double elapsed = Milliseconds(Clock::now() - begin);
    Check(holds);
    return elapsed;
  });
}

Figures Measure(const solibre::display::MappedText &text) {
  Figures figures;
  const std::string_view bytes = text.bytes;
  const double scalar_check =
      TimeIsText(bytes, [](std::string_view text) {
        return scene::IsText(text, scene::TextCheckPath::kScalar);
      }).Value();
  const double native_check = TimeIsText(bytes, [](std::string_view text) {
                                return scene::IsText(text);
                              }).Value();
  // Each run is the first frame of a rig that has laid out and shaped
  // nothing of the text (R6).
  figures.first_native = speed::Repeat([&text] {
    Rig fresh(text);
    return Milliseconds(fresh.FirstFrame());
  });
  // The first frame with the scalar path's check in place of the native one.
  figures.first_scalar =
      figures.first_native.Value() - native_check + scalar_check;
  std::println("  IsText of the text: scalar {:.1f} ms, native {:.1f} ms",
               scalar_check, native_check);

  // The keys and applies run on one more rig, past its first frame.
  Rig rig(text);
  (void)rig.FirstFrame();

  const std::size_t caret = MiddleOf(bytes);
  std::println("  caret at byte {} of {}", caret, bytes.size());
  std::vector<double> keys;
  std::vector<double> applies;
  toolkit::AreaCopy copy;
  HeapMemory memory;
  Check(copy.Set(bytes, memory).has_value());
  (void)copy.TakeToSend();
  Check(copy.Answered(std::nullopt));
  for (std::size_t i = 0; i < kKeys; ++i) {
    keys.push_back(Milliseconds(rig.Type(caret + i)));
    const toolkit::TextChange typed{.start = caret + i,
                                    .removed = {},
                                    .inserted = "a",
                                    .caret_before = caret + i,
                                    .anchor_before = caret + i,
                                    .caret_after = caret + i + 1,
                                    .anchor_after = caret + i + 1};
    const auto begin = Clock::now();
    const auto applied = copy.ApplyChange(typed, false);
    applies.push_back(Milliseconds(Clock::now() - begin));
    Check(applied.has_value());
  }
  figures.key_p95 = P95(keys);
  figures.apply_p95 = P95(applies);
  return figures;
}

// Prints a figure of `text`, and whether it fails.
bool Report(std::string_view text, std::string_view name, double value,
            double target) {
  return speed::ReportFigure("text-area-speed",
                             std::format("{} {}", text, name), value, target);
}

// Prints the runs of `timing`, then its figure, and whether it fails.
bool ReportRepeated(std::string_view text, std::string_view name,
                    const speed::RepeatedTiming &timing, double target) {
  speed::ReportRuns("text-area-speed", std::format("{} {}", text, name),
                    timing);
  return Report(text, name, timing.Value(), target);
}

// `kTextBytes` of `piece`, repeated.
std::string Repeated(std::string_view piece) {
  std::string text;
  text.reserve(kTextBytes + piece.size());
  while (text.size() < kTextBytes) {
    text += piece;
  }
  return text;
}

// The time the rope takes to sum 128 MiB of each kind of text (text-editor
// R45, toolkit-polish R44): ASCII lines, CR LF lines, and text heavy in 0xE2.
bool MeasureRopeBuilds() {
  struct Kind {
    const char *name;
    std::string_view piece;
  };
  constexpr std::array<Kind, 3> kKinds = {
      {{.name = "ASCII", .piece = "some ascii words, a line\n"},
       {.name = "CR LF", .piece = "some words, a line\r\n"},
       {.name = "0xE2-heavy",
        .piece = "\xE2\x82\xAC\xE2\x80\xA2\xE2\x80\xA8 \xE2\x80\xA7\n"}}};
  bool failed = false;
  for (const Kind &kind : kKinds) {
    const std::string text = Repeated(kind.piece);
    const speed::RepeatedTiming timing = speed::Repeat([&text] {
      const auto begin = Clock::now();
      const auto rope = scene::TextRope::FromBytes(text);
      const double elapsed = Milliseconds(Clock::now() - begin);
      Check(rope.has_value() && rope->Size() == text.size());
      return elapsed;
    });
    failed |=
        ReportRepeated(kind.name, "rope build", timing, kRopeBuildTargetMs);
  }
  return failed;
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  bool failed = MeasureRopeBuilds();
  struct Entry {
    const char *name;
    std::string (*make)();
  };
  constexpr std::array<Entry, 2> kTexts = {
      {{.name = "prose", .make = Prose},
       {.name = "short lines", .make = ShortLines}}};
  for (const auto &entry : kTexts) {
    std::println("text-area-speed: {}", entry.name);
    const Figures figures = Measure(Sealed(entry.make()));
    failed |= ReportRepeated(entry.name, "first frame (native IsText)",
                             figures.first_native, kFirstFrameTargetMs);
    failed |= Report(entry.name, "first frame (scalar IsText)",
                     figures.first_scalar, kFirstFrameTargetMs);
    failed |= Report(entry.name, "key p95", figures.key_p95, kKeyTargetMs);
    failed |=
        Report(entry.name, "apply p95", figures.apply_p95, kApplyTargetMs);
  }
  return failed ? 1 : 0;
}
