// The toolkit and the whole scene worker joined, for the render tests of the
// demo, the desktop and Files: what the toolkit sends goes to a `Worker` over
// the real Unicode edge and the shipped fonts, and what the worker sends the
// app comes back from `Wait`. It sits beside `fake_platform.h`, which a test
// uses when the worker's own answers don't matter.
#ifndef TESTS_ORG_SOLIBRE_TOOLKIT_LOOPBACK_PLATFORM_H_
#define TESTS_ORG_SOLIBRE_TOOLKIT_LOOPBACK_PLATFORM_H_

#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../tests/support/cxx/expect.h"
#include "../../../services/org.solibre.display/tests/display-worker/core/fake_output.h"
#include "../../../services/org.solibre.display/tests/drawing/fixtures.h"
#include "../../../services/org.solibre.display/tests/render/reference.h"
#include "../../../services/org.solibre.display/tests/text/font_files.h"
#include "api/testing.h"
#include "core/app_role.h"
#include "core/frame.h"
#include "core/layout.h"
#include "core/ports.h"
#include "core/scene_draw.h"
#include "core/scene_tree.h"
#include "core/worker.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "fake_platform.h"
#include "integration/worker_fonts.h"
#include "kit/unique_fd.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "render/cpu_renderer.h"
#include "scene/text_layout.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/error.h"
#include "support.h"
#include "text/unicode.h"

// The numbers are the protocol's fixed point; the members are what the tests
// read and set.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
namespace solibre::toolkit::testing {

namespace app = display::protocol::app;
namespace worker_if = display::protocol::worker;
using display::testing::FakeWorkerOutput;
using solibre::testing::Expect;

/// What a worker is told of the app it serves.
struct StageOptions {
  double scale = 1;
  /// Whether the app is the desktop's, and the bundle folder it was started
  /// from (`environment`'s).
  bool desktop = false;
  std::string bundle;
  /// The screen's size in units, which the worker tells the app; 0 for none.
  int screen_width = 0;
  int screen_height = 0;
};

/// The core's side of a worker: its output, the real Unicode edge and the
/// shipped fonts at the scale, and the worker after its handshake.
class Stage {
 public:
  /// What runs after each frame `KeepFrames` keeps, given the buffer's pixels.
  using FrameHook = std::function<void(const display::testing::Image &frame)>;

  explicit Stage(double scale)
      : Stage(StageOptions{.scale = scale,
                           .desktop = false,
                           .bundle = "",
                           .screen_width = 0,
                           .screen_height = 0}) {}

  explicit Stage(const StageOptions &options)
      : scale_(options.scale),
        fonts_(display::testing::ShippedTheme(), options.scale),
        theme_(display::testing::ShippedTheme()),
        layouter_(fonts_.Get(), unicode_, options.scale),
        worker_(output_, unicode_) {
    output_.Say(display::testing::ShippedThemeText());
    output_.UseShaper(fonts_.Get());
    Expect(worker_
               .OnCore(worker_if::Hello{.min_version = worker_if::kMinVersion,
                                        .max_version = worker_if::kMaxVersion})
               .has_value());
    Expect(worker_
               .OnCore(worker_if::Start{.session = 3,
                                        .desktop = options.desktop,
                                        .bundle = options.bundle})
               .has_value());
    if (options.screen_width > 0) {
      Expect(worker_
                 .OnCore(worker_if::Screen{.width = options.screen_width,
                                           .height = options.screen_height})
                 .has_value());
    }
    worker_if::Theme theme;
    theme.text.bytes = 1;
    theme.scale = static_cast<std::uint32_t>(options.scale * 256);
    theme.fonts = static_cast<std::uint8_t>(display::FontFiles(theme_).size());
    Expect(worker_.OnCore(std::move(theme)).has_value());
    for (std::size_t i = 0; i < display::FontFiles(theme_).size(); ++i) {
      worker_if::Font font;
      font.font = kit::UniqueFd(::dup(1));
      Expect(worker_.OnCore(std::move(font)).has_value());
    }
  }

  [[nodiscard]] display::Worker &Core() { return worker_; }
  [[nodiscard]] FakeWorkerOutput &Output() { return output_; }
  [[nodiscard]] double Scale() const { return scale_; }

  /// The shipped theme the worker is styled by.
  [[nodiscard]] const display::Theme &ThemeOf() const { return theme_; }

  /// What the core does when the worker has nothing more to say: gives back
  /// the buffer of each frame the worker sent since the last call, as the
  /// display core does once it has shown it, and lets the time pass to the
  /// worker's next frame when that is due within a few frames (a button that
  /// changes fill is paced, as a moving window is). Whether it did anything
  /// the worker may answer, such as drawing the next frame, which comes with
  /// the rows it wants.
  bool Settle() {
    constexpr std::string_view kFrame = "core frame ";
    constexpr std::string_view kBuffer = " buffer ";
    // The pacing and the fades of a few frames, in microseconds.
    constexpr std::int64_t kWithin = 50000;
    bool did = false;
    for (; logged_ < output_.Log().size(); ++logged_) {
      const std::string &line = output_.Log().at(logged_);
      if (!line.starts_with(kFrame)) {
        continue;
      }
      const std::size_t at = line.find(kBuffer);
      Expect(at != std::string::npos);
      std::uint32_t buffer = 0;
      for (const char digit :
           std::string_view(line).substr(at + kBuffer.size())) {
        if (digit < '0' || digit > '9') {
          break;
        }
        buffer = (buffer * 10U) + static_cast<std::uint32_t>(digit - '0');
      }
      Expect(worker_.OnCore(worker_if::Release{buffer}).has_value());
      did = true;
    }
    const std::optional<std::int64_t> due = worker_.NextDeadline();
    if (due && *due - output_.Now() <= kWithin) {
      const std::size_t before = output_.Log().size();
      output_.Advance(std::max<std::int64_t>(*due - output_.Now(), 0) + 1);
      worker_.OnTime();
      did = did || output_.Log().size() != before;
    }
    return did;
  }

  /// Keeps what the worker draws into each buffer, from here on, so that
  /// `Frame` can give a window as the worker showed it, and gives each frame
  /// to `drawn`.
  void KeepFrames(FrameHook drawn = {}) {
    output_.OnDraw([this, drawn = std::move(drawn)](
                       display::BufferId buffer, int width, int height,
                       const display::DrawList &list,
                       const display::Region &region) {
      auto found = frames_.find(buffer);
      if (found == frames_.end()) {
        found =
            frames_.emplace(buffer, display::testing::Image(width, height, 0))
                .first;
      }
      display::CpuRenderer renderer;
      display::PixelTarget target = found->second.Target();
      renderer.Render(list, region, target);
      shown_[output_.WindowOf(buffer)] = buffer;
      if (drawn) {
        drawn(found->second);
      }
    });
  }
  /// The window as the worker last drew it, whole: what a frame holds that the
  /// scene's tree does not, such as a text area's text and caret.
  [[nodiscard]] display::testing::Image Frame(std::uint32_t window) const {
    const auto shown = shown_.find(window);
    Expect(shown != shown_.end());
    const auto found =
        shown == shown_.end() ? frames_.end() : frames_.find(shown->second);
    return found != frames_.end() ? found->second
                                  : display::testing::Image(1, 1, 0);
  }

  /// The tree drawn whole as the worker draws it, in a content box of `size`
  /// units, with every control in no state, unless `states` says, and every
  /// scroll at its top.
  [[nodiscard]] display::testing::Image Drawn(
      const display::Tree &tree, display::SizeD size, display::Variant variant,
      const display::StatesOf *states = nullptr) {
    const display::Layout layout = Laid(tree, size);
    display::ResolvedFrame frame;
    display::ResolveFrame(display::FrameInputs{.tree = &tree,
                                               .layout = &layout,
                                               .theme = &theme_,
                                               .variant = variant,
                                               .text = &layouter_,
                                               .motion = nullptr,
                                               .now = 0,
                                               .states = states,
                                               .fields = nullptr,
                                               .scrolls = nullptr},
                          frame);
    const display::PixelRect area = display::DeviceBounds(
        {.x = 0, .y = 0, .width = size.width, .height = size.height}, scale_);
    display::testing::Image image(area.width, area.height, 0);
    display::DrawList list;
    display::DrawFrame(list, frame, display::Region(area));
    display::CpuRenderer renderer;
    display::PixelTarget target = image.Target();
    renderer.Render(list, display::Region(area), target);
    return image;
  }

  /// A window's layout, as the worker lays out the same tree.
  [[nodiscard]] display::Layout Laid(const display::Tree &tree,
                                     display::SizeD size) {
    return display::LayOut(tree, size, theme_, layouter_);
  }

 private:
  double scale_;
  FakeWorkerOutput output_;
  display::Unicode unicode_;
  display::testing::LoadedFonts fonts_;
  display::Theme theme_;
  display::TextLayouter layouter_;
  display::Worker worker_;
  std::size_t logged_ = 0;
  std::map<display::BufferId, display::testing::Image> frames_;
  std::map<std::uint32_t, display::BufferId> shown_;
};

/// Pixels sealed in memory of the test: a descriptor of no memory.
class KeptPixels final : public detail::SealedPixels {
 public:
  [[nodiscard]] int Descriptor() const override { return -1; }
};

/// Seals each image's pixels by keeping them, which the loopback reads back
/// by the sealed object it was given.
class KeepingSealer final : public detail::PixelSealer {
 public:
  std::expected<std::shared_ptr<const detail::SealedPixels>, Error> Seal(
      std::span<const std::uint32_t> pixels, int /*width*/,
      int /*height*/) override {
    auto sealed = std::make_shared<const KeptPixels>();
    kept_[sealed.get()] = std::make_shared<const std::vector<std::uint32_t>>(
        pixels.begin(), pixels.end());
    return sealed;
  }

  /// The pixels sealed in `sealed`; none when it is not one of this sealer's.
  [[nodiscard]] display::SurfacePixels PixelsOf(
      const detail::SealedPixels *sealed) const {
    const auto found = kept_.find(sealed);
    return found == kept_.end() ? display::SurfacePixels() : found->second;
  }

 private:
  std::map<const detail::SealedPixels *, display::SurfacePixels> kept_;
};

/// The toolkit's message as the worker takes it; none for a surface, which
/// the loopback gives the worker beside its pixels.
inline std::optional<app::FromApp> ToWorker(const detail::Message &message) {
  return std::visit(
      [](const auto &concrete) -> std::optional<app::FromApp> {
        if constexpr (std::is_convertible_v<decltype(concrete), app::FromApp>) {
          return concrete;
        } else {
          return std::nullopt;
        }
      },
      message);
}

/// The toolkit and the whole worker joined: what the toolkit sends goes to the
/// worker, and a wait gives what the worker sent the app. When the worker has
/// nothing more to say, a wake gives an empty wait, then the next of the
/// test's steps runs, and when there is none the connection ends.
class Loopback final : public detail::Platform,
                       private detail::Transport,
                       private detail::Clock,
                       private detail::Waker {
 public:
  explicit Loopback(Stage &stage, bool desktop = false)
      : stage_(&stage), role_(desktop), mirror_(stage.Scale()) {
    mirror_.SetRole(role_);
  }

  [[nodiscard]] detail::Transport &Out() override { return *this; }
  [[nodiscard]] detail::Clock &Time() override { return *this; }
  [[nodiscard]] detail::Waker &Wakeup() override { return *this; }
  [[nodiscard]] detail::PixelSealer &Sealer() override { return sealer_; }
  [[nodiscard]] detail::IconFiles &Icons() override { return icons_; }
  [[nodiscard]] detail::TextMemory &Text() override { return text_; }
  [[nodiscard]] detail::TextFontsMaker &Fonts() override { return fonts_; }

  [[nodiscard]] detail::Received Wait(
      std::optional<detail::TimePoint> /*deadline*/,
      const std::vector<int> & /*watched*/) override {
    EndTurn();
    for (;;) {
      detail::Received received;
      received.messages = stage_->Output().TakeToApp();
      GiveTheLayout(received.messages);
      if (!received.messages.empty()) {
        BeginTurn();
        return received;
      }
      if (woken_) {
        woken_ = false;
        BeginTurn();
        return received;
      }
      if (idle_ && idle_()) {
        continue;
      }
      if (steps_.empty()) {
        received.ended = true;
        return received;
      }
      const std::function<void()> step = std::move(steps_.front());
      steps_.pop_front();
      step();
    }
  }

  /// Puts the worker of `stage`, which outlives the run, in the old one's
  /// place, as after a crash: it knows nothing, and the toolkit sends it all
  /// again once it is given its session.
  void Replace(Stage &stage) {
    stage.Output().Advance(stage_->Output().Now() - stage.Output().Now());
    stage_ = &stage;
    mirror_ = display::SceneTrees(stage.Scale());
    mirror_.SetRole(role_);
  }

  /// What the test does when the worker has nothing more to say.
  void Then(std::function<void()> step) { steps_.push_back(std::move(step)); }

  /// What the test does each time the worker has nothing more to say, before
  /// its next step and before the connection ends, such as the core releasing
  /// the buffers of the frames the worker sent: it says whether it did
  /// anything the worker may answer.
  void WhenIdle(std::function<bool()> hook) { idle_ = std::move(hook); }

  /// What the toolkit sent, in order, and the problems the worker found.
  [[nodiscard]] const std::vector<detail::Message> &Sent() const {
    return sent_;
  }
  [[nodiscard]] const std::vector<std::string> &Rejected() const {
    return rejected_;
  }
  /// Starts adding up the time the toolkit takes in its turns: what each turn
  /// takes between the wait that gave it its messages and the next wait, but
  /// for what its sends take in the worker and the mirror.
  void MeasureToolkitTime() { timing_ = true; }
  /// The time the toolkit's turns took so far, in nanoseconds, as far as the
  /// last wait.
  [[nodiscard]] std::int64_t ToolkitNanoseconds() const {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(toolkit_)
        .count();
  }

  /// The scene the worker was given, committed as it was.
  [[nodiscard]] const display::SceneTrees &Mirror() const { return mirror_; }
  /// The icon files the app reads, which a test fills.
  [[nodiscard]] FakeIconFiles &IconFiles() { return icons_; }

 private:
  [[nodiscard]] std::string Failure() const override { return {}; }

  // The worker's `text-theme` and its one font follow the first `environment`
  // the app is given, as the toolkit's text input lays its fields out by them
  // (file-tracking R39).
  void GiveTheLayout(std::vector<app::FromWorker> &messages) {
    if (layout_given_) {
      return;
    }
    const auto at =
        std::ranges::find_if(messages, [](const app::FromWorker &message) {
          return std::holds_alternative<app::Environment>(message);
        });
    if (at == messages.end()) {
      return;
    }
    layout_given_ = true;
    const auto next = messages.emplace(
        at + 1, app::TextTheme{.text = text_.Provide("theme"),
                               .variant = app::ThemeVariant::kLight,
                               .fonts = 1});
    messages.emplace(next + 1, app::TextFont{kit::UniqueFd(::dup(1))});
  }

  bool Send(const detail::Message &message,
            const detail::SealedPixels *pixels) override {
    if (!timing_) {
      return Deliver(message, pixels);
    }
    const auto began = TimingClock::now();
    const bool done = Deliver(message, pixels);
    away_ += TimingClock::now() - began;
    return done;
  }

  // The toolkit's message goes to the worker and the mirror.
  bool Deliver(const detail::Message &message,
               const detail::SealedPixels *pixels) {
    sent_.push_back(message);
    if (const auto *surface = std::get_if<app::SetSurfaceOut>(&message)) {
      SendSurface(*surface, sealer_.PixelsOf(pixels));
      return true;
    }
    if (const auto *area = std::get_if<app::SetAreaTextOut>(&message)) {
      // The text goes as its size alone: the worker's fake output gives the
      // text it maps, which a test says with `SayAreaText`.
      const auto made = [area] {
        app::SetAreaText set;
        set.window = area->window;
        set.node = area->node;
        set.text.bytes = area->text.bytes;
        set.serial = area->serial;
        return set;
      };
      FollowArea(made(), made().text.bytes);
      GiveCore(made());
      return true;
    }
    if (const auto *change = std::get_if<app::ChangeAreaTextOut>(&message)) {
      const auto made = [change] {
        app::ChangeAreaText made;
        made.window = change->window;
        made.node = change->node;
        made.serial = change->serial;
        made.after = change->after;
        made.start = change->start;
        made.end = change->end;
        made.text = change->text;
        made.text_memfd.bytes = change->text_memfd.bytes;
        made.caret = change->caret;
        made.anchor = change->anchor;
        return made;
      };
      FollowArea(made(), made().text_memfd.bytes);
      GiveCore(made());
      return true;
    }
    auto taken = ToWorker(message);
    if (!taken) {
      return true;
    }
    Follow(*taken);
    const auto done = stage_->Core().OnApp(*std::move(taken));
    if (!done) {
      rejected_.push_back(done.error());
    }
    return true;
  }

  // A text area's set or change goes to the mirror with the text the worker's
  // fake output maps for a memfd of `bytes`.
  template <typename Message>
  void FollowArea(Message message, std::uint64_t bytes) {
    app::Memfd memfd;
    memfd.bytes = bytes;
    auto mapped = stage_->Output().MapAreaText(std::move(memfd));
    Expect(mapped.has_value());
    if (mapped) {
      Expect(mirror_.Apply(app::FromApp(std::move(message)), {}, *mapped)
                 .has_value());
    }
  }

  // A message the core takes, its refusal kept.
  template <typename Message>
  void GiveCore(Message message) {
    const auto done = stage_->Core().OnApp(std::move(message));
    if (!done) {
      rejected_.push_back(done.error());
    }
  }

  // A surface as the worker takes it: the memory is not sent, only its size.
  static app::FromApp SurfaceFor(const app::SetSurfaceOut &surface) {
    app::SetSurface set;
    set.window = surface.window;
    set.node = surface.node;
    set.item = surface.item;
    set.pixels.bytes = surface.pixels.bytes;
    set.pixel_width = surface.pixel_width;
    set.pixel_height = surface.pixel_height;
    set.stride = surface.stride;
    set.alpha = surface.alpha;
    return set;
  }

  // A surface goes to the worker, which maps its pixels, and to the mirror.
  // One sent without pixels keeps those both hold.
  void SendSurface(const app::SetSurfaceOut &surface,
                   const display::SurfacePixels &kept) {
    if (surface.pixels.bytes != 0) {
      Expect(kept != nullptr);
      if (kept == nullptr) {
        return;
      }
      stage_->Output().UsePixels(kept);
    }
    Expect(mirror_.Apply(SurfaceFor(surface), kept).has_value());
    const auto done = stage_->Core().OnApp(SurfaceFor(surface));
    if (!done) {
      rejected_.push_back(done.error());
    }
  }

  // Whether the message is a request of the core, the desktop's or a
  // document's, or one of a text area's history, which no scene holds.
  static bool IsRequest(const app::FromApp &message) {
    // A pop-up's list, which the worker keeps and no scene holds.
    if (const auto *batch = std::get_if<app::MenuItems>(&message)) {
      return batch->kind == 2;
    }
    if (const auto *end = std::get_if<app::MenuItemsEnd>(&message)) {
      return end->kind == 2;
    }
    return std::holds_alternative<app::Activate>(message) ||
           std::holds_alternative<app::QuitApp>(message) ||
           std::holds_alternative<app::OpenSettings>(message) ||
           std::holds_alternative<app::OpenAbout>(message) ||
           std::holds_alternative<app::OpenPopUp>(message) ||
           std::holds_alternative<app::Pick>(message) ||
           std::holds_alternative<app::RaiseWindow>(message) ||
           std::holds_alternative<app::OpenDocument>(message);
  }

  // The same scene messages into a copy of the trees, to lay it out.
  void Follow(const app::FromApp &message) {
    if (std::holds_alternative<app::Commit>(message)) {
      (void)mirror_.Commit();
    } else if (std::holds_alternative<app::SetCaret>(message)) {
      // The mirror only lays out: where the caret is draws nothing there.
    } else if (!std::holds_alternative<app::Hello>(message) &&
               !std::holds_alternative<app::Join>(message) &&
               !std::holds_alternative<app::Pong>(message) &&
               !IsRequest(message)) {
      Expect(mirror_.Apply(message).has_value());
    }
  }

  detail::TimePoint Now() override {
    return detail::TimePoint(std::chrono::microseconds(stage_->Output().Now()));
  }
  void Wake() override { woken_ = true; }

  using TimingClock = std::chrono::steady_clock;

  // A turn of the toolkit begins when a wait gives it its messages.
  void BeginTurn() {
    if (timing_) {
      turn_began_ = TimingClock::now();
      away_ = {};
    }
  }

  // The turn ends at the next wait, and costs what it took less the sends.
  void EndTurn() {
    if (timing_ && turn_began_) {
      toolkit_ += TimingClock::now() - *turn_began_ - away_;
      turn_began_.reset();
    }
  }

  Stage *stage_;
  display::AppRole role_;
  display::SceneTrees mirror_;
  KeepingSealer sealer_;
  FakeTextMemory text_;
  WorkerMaker fonts_;
  bool layout_given_ = false;
  FakeIconFiles icons_;
  std::deque<std::function<void()>> steps_;
  std::function<bool()> idle_;
  std::vector<detail::Message> sent_;
  std::vector<std::string> rejected_;
  bool woken_ = false;
  bool timing_ = false;
  std::optional<TimingClock::time_point> turn_began_;
  TimingClock::duration away_{};
  TimingClock::duration toolkit_{};
};

/// Connects `application` over `platform`, waiting for the first
/// `environment` when `awaiting`.
inline std::expected<void, Error> JoinWorker(Application &application,
                                             std::unique_ptr<Loopback> platform,
                                             bool awaiting) {
  if (awaiting) {
    return detail::Connector::ConnectAwaiting(application, std::move(platform));
  }
  return detail::Connector::Connect(application, std::move(platform));
}

/// An app over a worker, to run until the worker and the toolkit have nothing
/// more to say.
struct Joined {
  /// Joins `application` to a worker told `options`: the first `environment`
  /// has come when the options give a screen.
  explicit Joined(const StageOptions &options) : stage(options) {
    auto owned = std::make_unique<Loopback>(stage, options.desktop);
    loop = owned.get();
    Expect(JoinWorker(application, std::move(owned), options.screen_width > 0)
               .has_value());
  }
  explicit Joined(double scale)
      : Joined(StageOptions{.scale = scale,
                            .desktop = false,
                            .bundle = "",
                            .screen_width = 0,
                            .screen_height = 0}) {}

  int Run() { return application.Run(); }

  Stage stage;
  Loopback *loop = nullptr;
  Application application;
};

/// What a case's rig over a `Joined` reads: the worker, the loop and the run.
/// The rig derives from it and adds what it holds.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct JoinedRig {
  explicit JoinedRig(const StageOptions &options) : joined(options) {}

  [[nodiscard]] Stage &Worker() { return joined.stage; }
  [[nodiscard]] Loopback &Loop() const { return *joined.loop; }
  [[nodiscard]] int Run() { return joined.Run(); }

  /// Runs the loop to its end, which has to leave nothing the worker rejected.
  void RunWithNothingRejected() {
    Expect(Run() == 1);
    Expect(Loop().Rejected().empty());
  }

  Joined joined;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The messages of one kind the rig's app has sent, in order.
template <typename Message, typename Rig>
std::vector<Message> Sent(const Rig &rig) {
  std::vector<Message> found;
  for (const auto &message : rig.Loop().Sent()) {
    if (const auto *one = std::get_if<Message>(&message)) {
      found.push_back(*one);
    }
  }
  return found;
}

/// The last message of one kind the rig's app has sent, if it sent any.
template <typename Message, typename Rig>
std::optional<Message> LastSent(const Rig &rig) {
  std::optional<Message> last;
  for (const auto &message : rig.Loop().Sent()) {
    if (const auto *one = std::get_if<Message>(&message)) {
      last = *one;
    }
  }
  return last;
}

/// The node whose `set-text` last held the text, in `window` unless it is 0;
/// 0 when none did.
inline std::uint32_t TextNode(const Loopback &loop, const std::string &text,
                              std::uint32_t window = 0) {
  std::uint32_t found = 0;
  for (const detail::Message &message : loop.Sent()) {
    if (const auto *set = std::get_if<app::SetText>(&message);
        set && (set->text == text && (window == 0 || set->window == window))) {
      found = set->node;
    }
  }
  return found;
}

/// The parent the app gave `node`, in `window` unless it is 0; 0 when it gave
/// none.
inline std::uint32_t ParentOf(const Loopback &loop, std::uint32_t node,
                              std::uint32_t window = 0) {
  for (const detail::Message &message : loop.Sent()) {
    if (const auto *add = std::get_if<app::NodeAdd>(&message);
        add && (add->node == node && (window == 0 || add->window == window))) {
      return add->parent;
    }
  }
  return 0;
}

/// The button holding `text`.
inline std::uint32_t ButtonWith(const Loopback &loop, const std::string &text) {
  return ParentOf(loop, TextNode(loop, text));
}

/// The box of a node in a layout; empty when it has none.
inline display::RectF BoxOf(const display::Layout &layout, std::uint32_t node) {
  return layout.Box(node).value_or(display::RectF{});
}

/// The worker's pointer message for a press or release at the centre of a
/// box of `window`, in device pixels, which are the box's units at scale 1,
/// made by the input event at `time_us` microseconds (desktop R73).
inline worker_if::Pointer At(worker_if::PointerKind kind,
                             const display::RectF &box,
                             std::uint32_t window = 1,
                             std::uint64_t time_us = 0) {
  return worker_if::Pointer{
      .window = window,
      .kind = kind,
      .button = worker_if::Button::kLeft,
      .x = static_cast<std::int32_t>((box.x + box.width / 2) * 256),
      .y = static_cast<std::int32_t>((box.y + box.height / 2) * 256),
      .time = time_us};
}

/// A press and a release at the middle of `box` of `window`, the press at
/// `time_us` microseconds of input time.
inline void Click(Stage &stage, const display::RectF &box,
                  std::uint32_t window = 1, std::uint64_t time_us = 0) {
  Expect(stage.Core()
             .OnCore(At(worker_if::PointerKind::kPress, box, window, time_us))
             .has_value());
  Expect(stage.Core()
             .OnCore(At(worker_if::PointerKind::kRelease, box, window, time_us))
             .has_value());
}

/// Focus on `window`, then a click on `box`.
inline void FocusAndClick(Stage &stage, const display::RectF &box,
                          std::uint32_t window = 1) {
  Expect(stage.Core()
             .OnCore(worker_if::Focus{.window = window, .focused = true})
             .has_value());
  Click(stage, box, window);
}

}  // namespace solibre::toolkit::testing
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

#endif  // TESTS_ORG_SOLIBRE_TOOLKIT_LOOPBACK_PLATFORM_H_
