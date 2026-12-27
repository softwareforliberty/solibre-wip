// The audit's measurement of a text area at the sizes text-editor Q3 names: a
// text area at scale 2, 640 units wide, holding 128 MiB of wrapped prose in
// paragraphs of at most 4 KiB but for a 1 MiB paragraph at its middle, and then
// 128 MiB of short lines. The text is in a sealed memfd that the worker maps,
// as it does, and the area is drawn in the shipped theme's mono font, shaped
// by HarfBuzz with the real Unicode edge, every frame rasterised. For each text
// it times, through the worker's core as the worker drives it, the first frame
// after the `set-area-text` (on the native `IsText` path and with the scalar
// path's check in its place), each of 200 keys typed at the text's middle and a
// Super+Down and a Super+Up, and the toolkit's copy applying each of those 200
// `area-edited`. Every figure is printed; one over its target fails the run.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <expected>
#include <memory>
#include <optional>
#include <print>
#include <ratio>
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
#include "core/window_scene.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "render/cpu_renderer.h"
#include "scene/area_editor.h"
#include "scene/keysyms.h"
#include "scene/text_check.h"
#include "scene/text_layout.h"
#include "scene/text_rope.h"
#include "shared/sealed.h"
#include "solibre/toolkit/error.h"
#include "text/fonts.h"
#include "text/unicode.h"

// The sizes and targets are the spec's Q3.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
namespace worker = solibre::display::protocol::worker;
namespace keysym = solibre::display::keysym;
namespace scene = solibre::display::scene;
namespace toolkit = solibre::toolkit::detail;
using Clock = std::chrono::steady_clock;
using solibre::display::testing::Added;
using solibre::display::testing::Image;
using solibre::display::testing::MemoryFonts;
using solibre::display::testing::Placed;

constexpr std::size_t kMiB = std::size_t{1} << 20;
constexpr std::size_t kTextBytes = 128 * kMiB;
constexpr std::size_t kLongParagraph = kMiB;
constexpr std::size_t kMostParagraph = 4096;
constexpr std::uint32_t kWindow = 1;
constexpr std::uint32_t kArea = 5;
constexpr int kWindowWidth = 700;
constexpr int kWindowHeight = 500;
constexpr int kAreaWidth = 640;
constexpr int kAreaHeight = 400;
constexpr int kAreaOrigin = 10;
constexpr double kScale = 2;
constexpr int kSubunit = 256;
constexpr std::int64_t kMicrosPerStep = 1000;
constexpr int kKeys = 200;

// The targets, from Q3.
constexpr double kFirstFrameLimitMs = 100.0;
constexpr double kKeyLimitMs = 33.0;
constexpr double kApplyLimitMs = 1.0;
constexpr double kRopeBuildLimitMs = 100.0;

double Milliseconds(Clock::duration span) {
  return std::chrono::duration<double, std::milli>(span).count();
}

// The 95th percentile of `samples`, nearest rank.
double P95(std::vector<double> samples) {
  std::ranges::sort(samples);
  const auto rank = static_cast<std::size_t>(
      std::ceil(0.95 * static_cast<double>(samples.size())));
  return samples.at(std::max<std::size_t>(rank, 1) - 1);
}

// A reproducible stream of numbers.
class Numbers {
 public:
  std::uint32_t Next() {
    state_ = state_ * 6364136223846793005ULL + 1442695040888963407ULL;
    return static_cast<std::uint32_t>(state_ >> 33);
  }

 private:
  std::uint64_t state_ = 12345;
};

// Words of one to ten letters, `bytes` of them, ending in a line feed.
void AppendParagraph(std::string &text, std::size_t bytes, Numbers &numbers) {
  const std::size_t stop = text.size() + bytes - 1;
  while (text.size() < stop) {
    const std::size_t length = numbers.Next() % 10 + 1;
    for (std::size_t i = 0; i < length && text.size() < stop; ++i) {
      text.push_back(static_cast<char>('a' + numbers.Next() % 26));
    }
    if (text.size() < stop) {
      text.push_back(' ');
    }
  }
  text.push_back('\n');
}

// 128 MiB of prose in paragraphs of up to 4 KiB, but for 1 MiB at the middle.
std::string Prose() {
  Numbers numbers;
  std::string text;
  text.reserve(kTextBytes + kMostParagraph);
  const std::size_t middle = (kTextBytes - kLongParagraph) / 2;
  while (text.size() < kTextBytes) {
    if (text.size() >= middle && text.size() < middle + kMostParagraph) {
      AppendParagraph(text, kLongParagraph, numbers);
    } else {
      AppendParagraph(text, 200 + numbers.Next() % (kMostParagraph - 200),
                      numbers);
    }
  }
  return text;
}

// 128 MiB of lines of 10 to 60 bytes.
std::string ShortLines() {
  Numbers numbers;
  std::string text;
  text.reserve(kTextBytes + kMostParagraph);
  while (text.size() < kTextBytes) {
    AppendParagraph(text, 10 + numbers.Next() % 50, numbers);
  }
  return text;
}

void Check(bool holds) {
  if (!holds) {
    std::fputs("text-area-speed: the measurement went wrong\n", stderr);
    std::exit(2);
  }
}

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
  return {
      std::make_shared<const solibre::display::Mapping>(*std::move(mapping)),
      bytes};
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
        styling_{&theme_, &layouter_, &unicode_} {
    Check(trees_
              .Apply(app::CreateWindow{kWindow, "t", kWindowWidth,
                                       kWindowHeight, 64, 64, false})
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
    Check(trees_.Apply(std::move(set), {}, text_).has_value());
    const solibre::display::CommitResult result = trees_.Commit();
    const solibre::display::ChangedWindow none;
    scene_->OnCommit(trees_.Committed(kWindow)->tree,
                     result.changed.empty() ? none : result.changed.front(),
                     now_, styling_);
    Draw(scene_->Frame(now_, styling_));
    return Clock::now() - begin;
  }

  // The area is scrolled by `dy` points of a finger.
  void ScrollBy(int dy) {
    Pointer(worker::PointerKind::kMotion, kAreaWidth / 2, kAreaHeight / 2);
    scene_->OnScroll({kWindow, worker::ScrollSource::kFinger, 0, dy, false},
                     now_);
    Settle();
  }

  // A press at the area's centre, released: the caret goes there.
  void ClickCentre() {
    Pointer(worker::PointerKind::kPress, kAreaWidth / 2, kAreaHeight / 2);
    Pointer(worker::PointerKind::kRelease, kAreaWidth / 2, kAreaHeight / 2);
    Settle();
  }

  // Types `typed` and gives where it was inserted and the time the key took
  // to lay out and draw, with the edit written into the trees.
  struct Typed {
    solibre::display::AreaChange change;
    Clock::duration took{};
  };
  Typed Type(std::string_view typed) {
    const auto begin = Clock::now();
    (void)scene_->OnKey(
        worker::Key{kWindow, keysym::kLowerA, std::string(typed), true, false},
        now_, styling_);
    auto changes = Settle();
    const Clock::duration took = Clock::now() - begin;
    Check(changes.size() == 1);
    return {std::move(changes.front()), took};
  }

  // A movement key with Super held, and the time that took.
  Clock::duration SuperKey(std::uint32_t key) {
    Key(keysym::kSuperLeft, true);
    const auto begin = Clock::now();
    Key(key, true);
    Settle();
    const Clock::duration took = Clock::now() - begin;
    Key(key, false);
    Key(keysym::kSuperLeft, false);
    return took;
  }

 private:
  void Key(std::uint32_t key, bool pressed) {
    (void)scene_->OnKey(worker::Key{kWindow, key, "", pressed, false}, now_,
                        styling_);
  }

  void Pointer(worker::PointerKind kind, int x, int y) {
    now_ += kMicrosPerStep;
    scene_->OnPointer(
        {kWindow, kind, worker::Button::kLeft, (x + kAreaOrigin) * kSubunit,
         (y + kAreaOrigin) * kSubunit},
        now_, styling_);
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

  // Writes the edits the scene made into the trees, as the worker does, then
  // makes and draws the frame; gives the edits.
  std::vector<solibre::display::AreaChange> Settle() {
    now_ += kMicrosPerStep;
    std::vector<solibre::display::AreaChange> made;
    for (auto &taken : scene_->TakeAreaChanges()) {
      Check(trees_.ApplyAreaEdit(kWindow, taken.node, taken.change.text)
                .has_value());
      scene_->AreaEdited(taken.node, taken.change, now_, styling_);
      made.push_back(std::move(taken.change));
    }
    Draw(scene_->Frame(now_, styling_));
    return made;
  }

  solibre::display::MappedText text_;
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
    return toolkit::SealedText{std::make_shared<const HeapSealed>(),
                               toolkit::MappedText{keeper, *keeper}};
  }
  [[nodiscard]] std::expected<toolkit::MappedText, solibre::toolkit::Error> Map(
      const app::Memfd & /*memfd*/) override {
    return std::unexpected(solibre::toolkit::Error::kNoMemory);
  }
};

// Scrolls the area by `points` of a finger, in events of a size one can hold.
void ScrollPoints(Rig &rig, double points) {
  constexpr double kMostAtOnce = 1e9;
  while (points != 0) {
    const double now = std::clamp(points, -kMostAtOnce, kMostAtOnce);
    rig.ScrollBy(static_cast<int>(now));
    points -= now;
  }
}

// Moves the caret to the middle of the text: scrolls by the distance that a
// typed character's place in the text says is left, a few times over.
std::size_t PlaceCaretAtMiddle(Rig &rig, std::size_t size) {
  const auto target = static_cast<double>(size) / 2;
  constexpr double kCloseEnough = static_cast<double>(kLongParagraph) / 4;
  double points = 0;
  double bytes = 0;
  double step = 4e6;
  for (int attempt = 0; attempt < 12; ++attempt) {
    ScrollPoints(rig, step);
    rig.ClickCentre();
    const auto at = static_cast<double>(rig.Type("x").change.start);
    if (std::abs(at - target) < kCloseEnough) {
      return static_cast<std::size_t>(at);
    }
    points += step;
    const double rate = at > 0 ? at / points : bytes / points;
    if (rate <= 0) {
      step *= 4;
      continue;
    }
    bytes = at;
    step = (target - at) / rate;
  }
  std::fputs("text-area-speed: the caret did not reach the middle\n", stderr);
  std::exit(2);
}

struct Figures {
  double first_native = 0;
  double first_scalar = 0;
  double key_p95 = 0;
  double apply_p95 = 0;
};

Figures Measure(const solibre::display::MappedText &text) {
  Figures figures;
  const std::string_view bytes = text.bytes;
  const auto timed = [&bytes](auto check) {
    const auto begin = Clock::now();
    if (!check(bytes)) {
      std::exit(2);
    }
    return Milliseconds(Clock::now() - begin);
  };
  const double scalar_check = timed([](std::string_view text) {
    return scene::IsText(text, scene::TextCheckPath::kScalar);
  });
  const double native_check =
      timed([](std::string_view text) { return scene::IsText(text); });
  Rig rig(text);
  figures.first_native = Milliseconds(rig.FirstFrame());
  // The first frame with the scalar path's check in place of the native one.
  figures.first_scalar = figures.first_native - native_check + scalar_check;
  std::println("  IsText of the text: scalar {:.1f} ms, native {:.1f} ms",
               scalar_check, native_check);

  const std::size_t caret = PlaceCaretAtMiddle(rig, bytes.size());
  std::println("  caret at byte {} of {}", caret, bytes.size());
  std::vector<double> keys;
  std::vector<double> applies;
  toolkit::AreaCopy copy;
  HeapMemory memory;
  Check(copy.Set(bytes, memory).has_value());
  (void)copy.TakeToSend();
  Check(copy.Answered(std::nullopt));
  std::uint32_t serial = 0;
  for (int i = 0; i < kKeys; ++i) {
    auto typed = rig.Type("a");
    keys.push_back(Milliseconds(typed.took));
    app::AreaEdited edited;
    edited.window = kWindow;
    edited.node = kArea;
    edited.serial = ++serial;
    edited.start = typed.change.start;
    edited.end = typed.change.end;
    edited.text = solibre::display::testing::Joined(typed.change.inserted);
    const auto begin = Clock::now();
    const auto applied = copy.Apply(edited, memory);
    applies.push_back(Milliseconds(Clock::now() - begin));
    Check(applied.has_value());
  }
  const double down = Milliseconds(rig.SuperKey(keysym::kDown));
  const double up = Milliseconds(rig.SuperKey(keysym::kUp));
  std::println("  Super+Down {:.1f} ms, Super+Up {:.1f} ms", down, up);
  keys.push_back(down);
  keys.push_back(up);
  figures.key_p95 = P95(keys);
  figures.apply_p95 = P95(applies);
  return figures;
}

// Prints a figure and whether it is over its limit.
bool Report(const char *text, const char *name, double value, double limit) {
  const bool over = value > limit;
  std::println("text-area-speed: {} {} {:.2f} ms (limit {:.2f} ms){}", text,
               name, value, limit, over ? " OVER" : "");
  return over;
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
      {{"ASCII", "some ascii words, a line\n"},
       {"CR LF", "some words, a line\r\n"},
       {"0xE2-heavy", "\xE2\x82\xAC\xE2\x80\xA2\xE2\x80\xA8 \xE2\x80\xA7\n"}}};
  bool failed = false;
  for (const Kind &kind : kKinds) {
    const std::string text = Repeated(kind.piece);
    const auto begin = Clock::now();
    const auto rope = scene::TextRope::FromBytes(text);
    const double elapsed = Milliseconds(Clock::now() - begin);
    Check(rope.has_value() && rope->Size() == text.size());
    failed |= Report(kind.name, "rope build", elapsed, kRopeBuildLimitMs);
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
      {{"prose", Prose}, {"short lines", ShortLines}}};
  for (const auto &entry : kTexts) {
    std::println("text-area-speed: {}", entry.name);
    const Figures figures = Measure(Sealed(entry.make()));
    failed |= Report(entry.name, "first frame (native IsText)",
                     figures.first_native, kFirstFrameLimitMs);
    failed |= Report(entry.name, "first frame (scalar IsText)",
                     figures.first_scalar, kFirstFrameLimitMs);
    failed |= Report(entry.name, "key p95", figures.key_p95, kKeyLimitMs);
    failed |= Report(entry.name, "apply p95", figures.apply_p95, kApplyLimitMs);
  }
  return failed ? 1 : 0;
}
