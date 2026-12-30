// A libFuzzer harness over a text area in the worker's core (text-editor Q2,
// R2 to R10, R42 to R44): the first two bytes say how many of the following
// bytes are the area's text, which is skipped if it is not text, and each three
// bytes after them are a key, a pointer event, a scroll or the clock moving.
// Whatever the events, the area's text stays text, the scene makes no edit of
// it (the toolkit does), and the frames hold finite lines.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "../../drawing/fixtures.h"
#include "../core/placed.h"
#include "../core/shown_text.h"
#include "core/scene_tree.h"
#include "core/window_scene.h"
#include "drawing/theme.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene/keysyms.h"
#include "scene/text_check.h"
#include "scene/text_layout.h"
#include "text/unicode.h"

namespace {

namespace app = solibre::display::protocol::app;
namespace worker = solibre::display::protocol::worker;
namespace keysym = solibre::display::keysym;
using solibre::display::testing::Added;
using solibre::display::testing::Placed;

// The most bytes of the input: 64 KiB of text and the events after it.
constexpr std::size_t kKiB = 1024;
constexpr std::size_t kMostText = 64 * kKiB;
constexpr std::size_t kMostEvents = 256;
constexpr std::size_t kHeaderBytes = 2;
constexpr std::size_t kEventBytes = 3;
constexpr std::uint32_t kWindow = 1;
constexpr std::uint32_t kArea = 5;
constexpr int kWindowSize = 240;
constexpr int kAreaSize = 200;
constexpr int kAreaOrigin = 10;
// The smallest size the window may be given.
constexpr int kLeastSize = 64;
// Pointer places are in 1/256 of a unit.
constexpr int kSubunit = 256;
constexpr std::int64_t kStart = 1000;
constexpr std::int64_t kStepMicros = 7000;
constexpr double kWheelStep = 3;
constexpr std::uint8_t kWheelCentre = 128;
constexpr unsigned kByteBits = 8;
constexpr std::uint8_t kEventKinds = 7;
constexpr std::uint8_t kScrollKind = 5;
constexpr std::int64_t kStepKinds = 8;

// Ends the run when `holds` doesn't.
void Require(bool holds) {
  if (!holds) {
    std::abort();
  }
}

// The keys the events press: the movement and editing keys, the modifiers and
// letters that make the shortcuts.
constexpr std::array<std::uint32_t, 24> kKeys = {
    keysym::kLeft,       keysym::kRight,        keysym::kUp,
    keysym::kDown,       keysym::kHome,         keysym::kEnd,
    keysym::kPageUp,     keysym::kPageDown,     keysym::kBackSpace,
    keysym::kDelete,     keysym::kReturn,       keysym::kTab,
    keysym::kShiftLeft,  keysym::kControlLeft,  keysym::kSuperLeft,
    keysym::kAltLeft,    keysym::kLowerA,       keysym::kLowerZ,
    keysym::kUpperZ,     keysym::kSpace,        keysym::kShiftRight,
    keysym::kSuperRight, keysym::kControlRight, keysym::kAltRight};

// Text a key types, chosen by the event's last byte.
constexpr std::array<std::string_view, 7> kTyped = {
    "a", "\xC3\xA9", "\xE2\x82\xAC", "\xF0\x9F\x98\x80", "fi", " ", "\n"};

std::string TypedBy(std::uint32_t key, std::uint8_t pick) {
  if (key == keysym::kReturn) {
    return "\n";
  }
  if (key == keysym::kTab) {
    return "\t";
  }
  if (key == keysym::kLowerA || key == keysym::kSpace) {
    return std::string(kTyped.at(pick % kTyped.size()));
  }
  return {};
}

// The window, its area and the scene, driven the way the worker drives them.
class Rig {
 public:
  explicit Rig(std::string_view text)
      : trees_(kWindow),
        layouter_(shaper_, unicode_, 1),
        theme_(solibre::display::testing::SampleTheme()),
        styling_{.theme = &theme_, .text = &layouter_, .unicode = &unicode_} {
    Require(trees_
                .Apply(app::CreateWindow{.window = kWindow,
                                         .title = "t",
                                         .width = kWindowSize,
                                         .height = kWindowSize,
                                         .min_width = kLeastSize,
                                         .min_height = kLeastSize,
                                         .resizable = false})
                .has_value());
    Require(trees_.Apply(Added(kArea, app::NodeKind::kTextArea)).has_value());
    auto area = Placed<app::SetTextArea>(kArea, kAreaOrigin, kAreaOrigin,
                                         kAreaSize, kAreaSize);
    area.font = "font.body";
    area.colour = "text.body";
    area.item.enabled = true;
    Require(trees_.Apply(area).has_value());
    const auto keeper = std::make_shared<const std::string>(text);
    app::SetAreaText set;
    set.window = kWindow;
    set.node = kArea;
    Require(
        trees_
            .Apply(std::move(set), {},
                   solibre::display::MappedText{
                       .keeper = keeper, .bytes = std::string_view(*keeper)})
            .has_value());
    scene_ = solibre::display::testing::ShownFocused(trees_, kWindow, now_,
                                                     styling_);
    (void)scene_->Frame(now_, styling_);
  }

  void Key(std::uint32_t key, bool pressed, const std::string &typed) {
    (void)scene_->OnKey(worker::Key{.window = kWindow,
                                    .keysym = key,
                                    .text = typed,
                                    .pressed = pressed,
                                    .repeat = false},
                        now_, styling_);
  }

  void Pointer(worker::PointerKind kind, int x, int y) {
    scene_->OnPointer({.window = kWindow,
                       .kind = kind,
                       .button = worker::Button::kLeft,
                       .x = x * kSubunit,
                       .y = y * kSubunit},
                      now_, styling_);
  }

  void Scroll(int dy) {
    scene_->OnScroll({.window = kWindow,
                      .source = worker::ScrollSource::kWheel,
                      .dx = 0,
                      .dy = dy,
                      .stop = false},
                     now_);
  }

  // Time moves, the held button scrolls, the frame is made, and the points and
  // the shown part the scene tells the app are taken, as the worker takes them
  // (R40: the toolkit makes every edit, so the scene makes none).
  void Settle(std::int64_t advance) {
    now_ += advance;
    scene_->OnTime(now_);
    (void)scene_->Frame(now_, styling_);
    (void)scene_->TakeTextViewports();
    (void)scene_->TakeTextPointers();
    CheckState();
  }

 private:
  void CheckState() const {
    Require(solibre::display::scene::IsText(
        solibre::display::testing::Joined(trees_.Text(kWindow, kArea))));
    for (const auto &node : scene_->Shown().nodes) {
      for (const auto &line : node.area_lines) {
        Require(std::isfinite(line.origin.x) && std::isfinite(line.origin.y));
      }
    }
  }

  solibre::display::SceneTrees trees_;
  solibre::display::testing::FakeShaper shaper_;
  solibre::display::Unicode unicode_;
  solibre::display::TextLayouter layouter_;
  solibre::display::Theme theme_;
  solibre::display::Styling styling_;
  std::unique_ptr<solibre::display::WindowScene> scene_;
  std::int64_t now_ = kStart;
};

// One event of three bytes.
void Play(Rig &rig, std::span<const std::uint8_t, kEventBytes> event) {
  const std::uint8_t kind = event[0] % kEventKinds;
  const int x = event[1] % (kWindowSize + 16) - 8;
  const int y = event[2] % (kWindowSize + 16) - 8;
  const std::uint32_t key = kKeys.at(event[1] % kKeys.size());
  switch (kind) {
    case 0:
      rig.Key(key, true, TypedBy(key, event[2]));
      break;
    case 1:
      rig.Key(key, false, {});
      break;
    case 2:
      rig.Pointer(worker::PointerKind::kPress, x, y);
      break;
    case 3:
      rig.Pointer(worker::PointerKind::kMotion, x, y);
      break;
    case 4:
      rig.Pointer(worker::PointerKind::kRelease, x, y);
      break;
    case kScrollKind:
      rig.Scroll(static_cast<int>((event[1] - kWheelCentre) * kWheelStep));
      break;
    default:
      break;
  }
  rig.Settle(kStepMicros * (event[2] % kStepKinds + 1));
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data,
                                      std::size_t size) {
  const std::span<const std::uint8_t> input(data, size);
  if (input.size() < kHeaderBytes) {
    return 0;
  }
  const std::size_t asked =
      std::size_t{input[0]} | (std::size_t{input[1]} << kByteBits);
  const auto body = input.subspan(kHeaderBytes);
  const std::size_t length = std::min({asked * 2, body.size(), kMostText});
  // The bytes are text to the scene, which takes a view of chars.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const std::string_view text(reinterpret_cast<const char *>(body.data()),
                              length);
  if (!solibre::display::scene::IsText(text)) {
    return 0;
  }
  Rig rig(text);
  const auto events = body.subspan(length);
  const std::size_t count = std::min(events.size() / kEventBytes, kMostEvents);
  for (std::size_t i = 0; i < count; ++i) {
    Play(rig, events.subspan(i * kEventBytes).first<kEventBytes>());
  }
  return 0;
}
