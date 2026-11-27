// Covers: toolkit-demo R30, R34, R35, R48, R53, R56, R58, R70
//
// The demo over the whole scene worker: the toolkit's sends go to a `Worker`
// over the real Unicode edge and the shipped fonts, and what the worker sends
// the app comes back from `Wait`. The first transaction is accepted at both
// scales, the rows the worker wants are the rows the list shows, a click on
// the freeze button marks the app not responding and then responding, and the
// demo's boxes are those the smoke test clicks.
#include <unistd.h>

#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <sstream>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "../../org.solibre.display/display-worker/core/fake_output.h"
#include "../../org.solibre.display/drawing/fixtures.h"
#include "../../org.solibre.display/render/reference.h"
#include "../../org.solibre.display/text/font_files.h"
#include "../../support/check.h"
#include "../../support/cxx/expect.h"
#include "api/testing.h"
#include "core/frame.h"
#include "core/layout.h"
#include "core/ports.h"
#include "core/scene_draw.h"
#include "core/scene_tree.h"
#include "core/scroller.h"
#include "core/text_layout.h"
#include "core/tokens.h"
#include "core/worker.h"
#include "demo_window.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "kit/unique_fd.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "render/cpu_renderer.h"
#include "scene/values.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/error.h"
#include "sys/unicode.h"

// The numbers are scales, sizes and the spec's boxes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
namespace worker_if = solibre::display::protocol::worker;
namespace detail = solibre::toolkit::detail;
using solibre::demo::DemoWindow;
using solibre::display::CpuRenderer;
using solibre::display::DeviceBounds;
using solibre::display::DrawList;
using solibre::display::FrameInputs;
using solibre::display::LayOut;
using solibre::display::Layout;
using solibre::display::PixelTarget;
using solibre::display::Region;
using solibre::display::ResolvedFrame;
using solibre::display::ResolveSpacing;
using solibre::display::SceneTrees;
using solibre::display::SizeD;
using solibre::display::TextLayouter;
using solibre::display::Thumb;
using solibre::display::Unicode;
using solibre::display::Variant;
using solibre::display::Worker;
using solibre::display::testing::FakeWorkerOutput;
using solibre::display::testing::FolderToWrite;
using solibre::display::testing::Image;
using solibre::display::testing::LoadedFonts;
using solibre::display::testing::MatchesReference;
using solibre::display::testing::ShippedTheme;
using solibre::display::testing::ShippedThemeText;
using solibre::testing::Expect;
using std::chrono::seconds;

constexpr std::uint32_t kWindow = 1;
constexpr int kRowHeight = 28;

// The core's side of a worker: its output, the real Unicode edge and the
// shipped fonts at the scale, and the worker after its handshake.
class Stage {
 public:
  explicit Stage(double scale)
      : scale_(scale),
        fonts_(ShippedTheme(), scale),
        theme_(ShippedTheme()),
        layouter_(fonts_.Get(), unicode_, scale),
        worker_(output_, unicode_) {
    output_.Say(ShippedThemeText());
    output_.UseShaper(fonts_.Get());
    Expect(worker_
               .OnCore(worker_if::Hello{worker_if::kMinVersion,
                                        worker_if::kMaxVersion})
               .has_value());
    Expect(worker_.OnCore(worker_if::Start{3}).has_value());
    worker_if::Theme theme;
    theme.text.bytes = 1;
    theme.scale = static_cast<std::uint32_t>(scale * 256);
    theme.fonts =
        static_cast<std::uint8_t>(solibre::display::FontFiles(theme_).size());
    Expect(worker_.OnCore(std::move(theme)).has_value());
    for (std::size_t i = 0; i < solibre::display::FontFiles(theme_).size();
         ++i) {
      worker_if::Font font;
      font.font = solibre::kit::UniqueFd(::dup(1));
      Expect(worker_.OnCore(std::move(font)).has_value());
    }
  }

  [[nodiscard]] Worker &Core() { return worker_; }
  [[nodiscard]] FakeWorkerOutput &Output() { return output_; }
  [[nodiscard]] double Scale() const { return scale_; }

  /// The shipped theme the worker is styled by.
  [[nodiscard]] const solibre::display::Theme &ThemeOf() const {
    return theme_;
  }

  /// The tree drawn whole as the worker draws it, in a content box of `size`
  /// units, with no control in any state and every scroll at its top.
  [[nodiscard]] Image Drawn(const solibre::display::Tree &tree, SizeD size,
                            Variant variant) {
    const Layout layout = Laid(tree, size);
    ResolvedFrame frame;
    solibre::display::ResolveFrame(
        FrameInputs{&tree, &layout, &theme_, variant, &layouter_, nullptr, 0,
                    nullptr, nullptr, nullptr},
        frame);
    const solibre::display::PixelRect area =
        DeviceBounds({0, 0, size.width, size.height}, scale_);
    Image image(area.width, area.height, 0);
    DrawList list;
    solibre::display::DrawFrame(list, frame, Region(area));
    CpuRenderer renderer;
    PixelTarget target = image.Target();
    renderer.Render(list, Region(area), target);
    return image;
  }

  /// A window's layout, as the worker lays out the same tree.
  [[nodiscard]] Layout Laid(const solibre::display::Tree &tree, SizeD size) {
    return LayOut(tree, size, theme_, layouter_);
  }

 private:
  double scale_;
  FakeWorkerOutput output_;
  Unicode unicode_;
  LoadedFonts fonts_;
  solibre::display::Theme theme_;
  TextLayouter layouter_;
  Worker worker_;
};

// The toolkit's message as the worker takes it; none for a surface, which
// travels as a descriptor the demo never sends.
std::optional<app::FromApp> ToWorker(const detail::Message &message) {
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

// The ports the toolkit needs of a platform, which only the pixel sealer
// refuses: the demo has no image.
class Refuses final : public detail::PixelSealer {
 public:
  std::expected<std::shared_ptr<const detail::SealedPixels>,
                solibre::toolkit::Error>
  Seal(std::span<const std::uint32_t> /*pixels*/, int /*width*/,
       int /*height*/) override {
    return std::unexpected(solibre::toolkit::Error::kOutOfRange);
  }
};

// The toolkit and the whole worker joined: what the toolkit sends goes to the
// worker, and a wait gives what the worker sent the app. When the worker has
// nothing more to say, the next of the test's steps runs, and when there is
// none the connection ends.
class Loopback final : public detail::Platform,
                       private detail::Transport,
                       private detail::Clock,
                       private detail::Waker {
 public:
  explicit Loopback(Stage &stage) : stage_(&stage), mirror_(stage.Scale()) {}

  [[nodiscard]] detail::Transport &Out() override { return *this; }
  [[nodiscard]] detail::Clock &Time() override { return *this; }
  [[nodiscard]] detail::Waker &Wakeup() override { return *this; }
  [[nodiscard]] detail::PixelSealer &Sealer() override { return sealer_; }

  [[nodiscard]] detail::Received Wait(
      std::optional<detail::TimePoint> /*deadline*/) override {
    for (;;) {
      detail::Received received;
      received.messages = stage_->Output().TakeToApp();
      // The worker wrote each edit into its trees; the mirror does the same.
      for (const app::FromWorker &message : received.messages) {
        if (const auto *edited = std::get_if<app::Edited>(&message)) {
          Expect(mirror_.ApplyEdit(edited->window, edited->node, edited->text)
                     .has_value());
        }
      }
      if (!received.messages.empty()) {
        return received;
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

  /// What the test does when the worker has nothing more to say.
  void Then(std::function<void()> step) { steps_.push_back(std::move(step)); }

  /// What the toolkit sent, in order, and the problems the worker found.
  [[nodiscard]] const std::vector<detail::Message> &Sent() const {
    return sent_;
  }
  [[nodiscard]] const std::vector<std::string> &Rejected() const {
    return rejected_;
  }
  /// The scene the worker was given, committed as it was.
  [[nodiscard]] const SceneTrees &Mirror() const { return mirror_; }

 private:
  bool Send(const detail::Message &message,
            const detail::SealedPixels * /*pixels*/) override {
    sent_.push_back(message);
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

  // The same scene messages into a copy of the trees, to lay it out.
  void Follow(const app::FromApp &message) {
    if (std::holds_alternative<app::Commit>(message)) {
      (void)mirror_.Commit();
    } else if (!std::holds_alternative<app::Hello>(message) &&
               !std::holds_alternative<app::Join>(message) &&
               !std::holds_alternative<app::Pong>(message)) {
      Expect(mirror_.Apply(message).has_value());
    }
  }

  detail::TimePoint Now() override {
    return detail::TimePoint(std::chrono::microseconds(stage_->Output().Now()));
  }
  void Wake() override {}

  Stage *stage_;
  SceneTrees mirror_;
  Refuses sealer_;
  std::deque<std::function<void()>> steps_;
  std::vector<detail::Message> sent_;
  std::vector<std::string> rejected_;
};

// The demo over a worker at a scale, run until the worker and the toolkit have
// nothing more to say.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Joined {
  explicit Joined(double scale) : stage(scale) {
    auto owned = std::make_unique<Loopback>(stage);
    loop = owned.get();
    Expect(
        detail::Connector::Connect(application, std::move(owned)).has_value());
    auto made = DemoWindow::Make(application, [this](seconds time) {
      slept.push_back(time);
      if (on_sleep) {
        on_sleep(time);
      }
    });
    Expect(made.has_value());
    if (made) {
      window = std::move(*made);
    }
  }

  int Run() { return application.Run(); }

  Stage stage;
  Loopback *loop = nullptr;
  solibre::toolkit::Application application;
  std::unique_ptr<DemoWindow> window;
  std::vector<seconds> slept;
  std::function<void(seconds)> on_sleep;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

// The node whose `set-text` holds the text; 0 when none does.
std::uint32_t TextNode(const Loopback &loop, const std::string &text) {
  for (const detail::Message &message : loop.Sent()) {
    if (const auto *set = std::get_if<app::SetText>(&message)) {
      if (set->text == text) {
        return set->node;
      }
    }
  }
  return 0;
}

std::uint32_t FieldNode(const Loopback &loop, const std::string &placeholder) {
  for (const detail::Message &message : loop.Sent()) {
    if (const auto *set = std::get_if<app::SetField>(&message)) {
      if (set->placeholder == placeholder) {
        return set->node;
      }
    }
  }
  return 0;
}

std::uint32_t ParentOf(const Loopback &loop, std::uint32_t node) {
  for (const detail::Message &message : loop.Sent()) {
    if (const auto *add = std::get_if<app::NodeAdd>(&message)) {
      if (add->node == node) {
        return add->parent;
      }
    }
  }
  return 0;
}

std::uint32_t ButtonWith(const Loopback &loop, const std::string &text) {
  return ParentOf(loop, TextNode(loop, text));
}

std::uint32_t ListNode(const Loopback &loop) {
  for (const detail::Message &message : loop.Sent()) {
    if (const auto *set = std::get_if<app::SetList>(&message)) {
      return set->node;
    }
  }
  return 0;
}

// The progress bar is the track, the box of fill progress.track.
std::uint32_t ProgressNode(const Loopback &loop) {
  for (const detail::Message &message : loop.Sent()) {
    if (const auto *set = std::get_if<app::SetBox>(&message)) {
      if (set->container.fill == "progress.track") {
        return set->node;
      }
    }
  }
  return 0;
}

// The demo's window laid out in a content box of `size` units.
Layout DemoLayout(Joined &joined, SizeD size) {
  return joined.stage.Laid(joined.loop->Mirror().Committed(kWindow)->tree,
                           size);
}

solibre::display::RectF BoxOf(const Layout &layout, std::uint32_t node) {
  return layout.Box(node).value_or(solibre::display::RectF{});
}

void TestTheFirstTransactionIsAcceptedAtBothScales() {
  for (const double scale : {1.0, 2.0}) {
    Joined joined(scale);
    Expect(joined.Run() == 1);
    Expect(joined.loop->Rejected().empty());
    const FakeWorkerOutput &output = joined.stage.Output();
    Expect(output.Count("core window 1 \"Demo\"") == 1);
    Expect(output.Count("core frame 1") >= 1);
  }
}

void TestTheWorkerWantsTheRowsTheListShowsAndTheDemoBuildsThem() {
  Joined joined(1);
  Expect(joined.Run() == 1);

  const std::uint32_t list = ListNode(*joined.loop);
  const Layout layout = DemoLayout(joined, {560, 640});
  const auto shown = static_cast<std::uint32_t>(
      std::ceil(BoxOf(layout, list).height / kRowHeight));
  Expect(shown >= 5);
  const FakeWorkerOutput &output = joined.stage.Output();
  // One request, from the first row, which reaches past the shown rows.
  Expect(output.Count("app rows-wanted") == 1);
  const std::string wanted = output.Log().at(output.Index("app rows-wanted"));
  Expect(
      wanted.starts_with("app rows-wanted 1 " + std::to_string(list) + " 0-"));
  const auto last = static_cast<std::uint32_t>(
      std::stoul(wanted.substr(wanted.rfind('-') + 1)));
  Expect(last >= shown);
  // The demo built each of those rows as a child of the list.
  std::set<std::uint32_t> built;
  for (const detail::Message &message : joined.loop->Sent()) {
    if (const auto *add = std::get_if<app::NodeAdd>(&message)) {
      if (add->parent == list) {
        built.insert(add->row);
      }
    }
  }
  for (std::uint32_t row = 0; row <= last; ++row) {
    Expect(built.contains(row));
  }
  Expect(built.size() == last + 1);
}

// The worker's pointer message for a press or release at the centre of a box,
// in device pixels, which are the box's units at scale 1.
worker_if::Pointer At(worker_if::PointerKind kind,
                      const solibre::display::RectF &box) {
  return worker_if::Pointer{
      kWindow, kind, worker_if::Button::kLeft,
      static_cast<std::int32_t>((box.x + box.width / 2) * 256),
      static_cast<std::int32_t>((box.y + box.height / 2) * 256)};
}

void TestAClickOnFreezeMarksTheAppNotRespondingAndThenResponding() {
  Joined joined(1);
  Stage &stage = joined.stage;
  joined.on_sleep = [&stage](seconds time) {
    // The worker's loop wakes at the ping's deadline while the app sleeps.
    stage.Output().Advance(
        std::chrono::duration_cast<std::chrono::microseconds>(time).count());
    stage.Core().OnTime();
  };
  // Once the first transaction is done, a press and a release on the button.
  joined.loop->Then([&joined, &stage] {
    const std::uint32_t freeze =
        ButtonWith(*joined.loop, "Freeze for 10 seconds");
    Expect(freeze != 0);
    const solibre::display::RectF box =
        BoxOf(DemoLayout(joined, {560, 640}), freeze);
    // jscpd:ignore-start (cases repeat their setup so each reads alone)
    Expect(box.width > 0);
    Expect(stage.Core()
               .OnCore(At(worker_if::PointerKind::kPress, box))
               .has_value());
    Expect(stage.Core()
               .OnCore(At(worker_if::PointerKind::kRelease, box))
               .has_value());
  });
  // jscpd:ignore-end
  Expect(joined.Run() == 1);

  Expect(joined.slept == std::vector<seconds>{seconds{10}});
  const FakeWorkerOutput &output = stage.Output();
  Expect(output.Count("core not-responding") == 1);
  Expect(output.Count("core responding") == 1);
  Expect(output.Index("core not-responding") < output.Index("core responding"));
  Expect(joined.loop->Rejected().empty());
}

// The smoke test's boxes: a line for each, `<name> <x> <y> <width> <height>`,
// in the pixels of a window at scale 2.
std::string BoxLines(Joined &joined, SizeD size, const std::string &prefix,
                     bool with_freeze, bool with_thumb) {
  const Layout layout = DemoLayout(joined, size);
  const Loopback &loop = *joined.loop;
  std::ostringstream lines;
  const auto line = [&](const std::string &name, std::uint32_t node) {
    const auto box = DeviceBounds(BoxOf(layout, node), 2);
    Expect(node != 0 && box.width > 0 && box.height > 0);
    lines << prefix << name << " " << box.x << " " << box.y << " " << box.width
          << " " << box.height << "\n";
  };
  line("field", FieldNode(loop, "Type something"));
  line("digits", FieldNode(loop, "Digits only"));
  line("count", ButtonWith(loop, "Count"));
  if (with_freeze) {
    line("freeze", ButtonWith(loop, "Freeze for 10 seconds"));
  }
  line("progress", ProgressNode(loop));
  line("list", ListNode(loop));
  if (with_thumb) {
    // The list's thumb at offset 0: the bar's width less 4 units wide, 2 in
    // from the list's right edge, as long as the thumb says.
    const std::uint32_t list = ListNode(loop);
    const auto box = BoxOf(layout, list);
    const double bar = ResolveSpacing(
        joined.stage.ThemeOf(),
        solibre::display::scene::Quantity{"scroll.bar.width", 0});
    const auto thumb =
        Thumb(box.height, layout.ContentHeight(list).value_or(0), 0);
    const auto shown = DeviceBounds(
        {box.x + box.width - 2 - (bar - 4), box.y, bar - 4, thumb.length}, 2);
    Expect(shown.width > 0 && shown.height > 0);
    lines << prefix << "list-thumb " << shown.x << " " << shown.y << " "
          << shown.width << " " << shown.height << "\n";
  }
  return lines.str();
}

// The two sets of boxes in one text. The `resized-` set holds the freeze
// button too, as the spec lists it.
std::string AllBoxLines(Joined &joined) {
  return BoxLines(joined, {560, 640}, "", false, true) +
         BoxLines(joined, {360, 540}, "resized-", true, false);
}

void TestTheDemosBoxesAreThoseTheSmokeTestClicks() {
  Joined joined(2);
  Expect(joined.Run() == 1);
  // The list takes the rest of the card, which the smoke rows need.
  const Layout layout = DemoLayout(joined, {560, 640});
  Expect(BoxOf(layout, ListNode(*joined.loop)).height >= 150);

  const std::string wanted = AllBoxLines(joined);
  if (const std::optional<std::string> folder = FolderToWrite()) {
    std::ofstream(*folder + "/demo-boxes.txt") << wanted;
    return;
  }
  std::ifstream file("tests/smoke/references/demo-boxes.txt");
  const std::string held((std::istreambuf_iterator<char>(file)),
                         std::istreambuf_iterator<char>());
  Expect(held == wanted);
}

// The demo's window, once its first transaction is done, drawn in a content
// box of `size` units at `scale`.
Image DemoImage(double scale, SizeD size, Variant variant) {
  Joined joined(scale);
  Expect(joined.Run() == 1);
  return joined.stage.Drawn(joined.loop->Mirror().Committed(kWindow)->tree,
                            size, variant);
}

// Covers: toolkit-demo R70, R58: the demo's window at 560 by 640 units, in the
// light and the dark theme, matches its reference.
void TestTheDemoLightAndDarkMatchTheirReferences() {
  const Image light = DemoImage(1, {560, 640}, Variant::kLight);
  Expect(light.width == 560 && light.height == 640);
  Expect(MatchesReference("demo-light", light));
  Expect(
      MatchesReference("demo-dark", DemoImage(1, {560, 640}, Variant::kDark)));
}

// Covers: toolkit-demo R70, R58: the demo's window at scale 2 matches its
// reference.
void TestTheDemoAtScaleTwoMatchesItsReference() {
  const Image image = DemoImage(2, {560, 640}, Variant::kLight);
  Expect(image.width == 1120 && image.height == 1280);
  Expect(MatchesReference("demo-scale-2", image));
}

// Whether a list or a scroll is above the entry: the rows of those are placed
// from their own frame.
bool InAFrame(const Joined &joined, const Layout &layout, std::size_t entry) {
  const auto &entries = layout.Entries();
  const auto &tree = joined.loop->Mirror().Committed(kWindow)->tree;
  std::size_t at = entry;
  while (at != 0) {
    at = entries.at(at).parent;
    const auto *node = tree.Find(entries.at(at).id);
    if (node != nullptr &&
        (std::holds_alternative<solibre::display::ListProps>(node->props) ||
         std::holds_alternative<solibre::display::ScrollProps>(node->props))) {
      return true;
    }
  }
  return false;
}

// How many nodes of the layout reach past the box of their parent, by more
// than half a unit, but for the rows of a list or a scroll.
int NodesPastTheirParent(const Joined &joined, const Layout &layout) {
  const auto &entries = layout.Entries();
  int past = 0;
  for (std::size_t i = 1; i < entries.size(); ++i) {
    if (InAFrame(joined, layout, i)) {
      continue;
    }
    const auto &box = entries.at(i).box;
    const auto &parent = entries.at(entries.at(i).parent).box;
    const bool inside = box.x >= parent.x - 0.5 && box.y >= parent.y - 0.5 &&
                        box.x + box.width <= parent.x + parent.width + 0.5 &&
                        box.y + box.height <= parent.y + parent.height + 0.5;
    past += inside ? 0 : 1;
  }
  return past;
}

// Covers: toolkit-demo R70, R57, R58: the demo's window resized to 360 by 480
// units matches its reference, and no part of it passes the box of the row or
// column that holds it.
void TestTheNarrowDemoMatchesItsReferenceAndKeepsEachPartInItsBox() {
  Joined joined(1);
  Expect(joined.Run() == 1);
  const SizeD size{360, 480};
  const Layout layout = DemoLayout(joined, size);
  Expect(NodesPastTheirParent(joined, layout) == 0);
  const Image image = joined.stage.Drawn(
      joined.loop->Mirror().Committed(kWindow)->tree, size, Variant::kLight);
  Expect(image.width == 360 && image.height == 480);
  Expect(MatchesReference("demo-narrow", image));
}

void Type(Stage &stage, std::uint32_t keysym, const std::string &text) {
  Expect(stage.Core()
             .OnCore(worker_if::Key{kWindow, keysym, text, true})
             .has_value());
  Expect(stage.Core()
             .OnCore(worker_if::Key{kWindow, keysym, text, false})
             .has_value());
}

// The text the worker's scene holds in the field.
std::string TextOf(const Loopback &loop, std::uint32_t field) {
  const auto *props = std::get_if<solibre::display::FieldProps>(
      &loop.Mirror().Committed(kWindow)->tree.Find(field)->props);
  Expect(props != nullptr);
  return props == nullptr ? std::string() : props->text;
}

// Covers: toolkit-demo R34, R35: the three edits reach the app, which answers
// each with the digits it holds; the answers to the first two are older than
// the field's latest edit and are ignored, so only the last, `1`, is left.
void TestTypingLettersAndADigitInTheDigitsFieldLeavesTheDigit() {
  Joined joined(1);
  Stage &stage = joined.stage;
  joined.loop->Then([&joined, &stage] {
    const std::uint32_t digits = FieldNode(*joined.loop, "Digits only");
    const solibre::display::RectF box =
        // jscpd:ignore-start (cases repeat their setup so each reads alone)
        BoxOf(DemoLayout(joined, {560, 640}), digits);
    Expect(stage.Core().OnCore(worker_if::Focus{kWindow, true}).has_value());
    Expect(stage.Core()
               .OnCore(At(worker_if::PointerKind::kPress, box))
               .has_value());
    Expect(stage.Core()
               .OnCore(At(worker_if::PointerKind::kRelease, box))
               .has_value());
    Type(stage, 0x61, "a");
    Type(stage, 0x62, "b");
    Type(stage, 0x31, "1");
  });
  Expect(joined.Run() == 1);
  Expect(joined.loop->Rejected().empty());
  // jscpd:ignore-end
  const std::uint32_t digits = FieldNode(*joined.loop, "Digits only");
  Expect(TextOf(*joined.loop, digits) == "1");
}

// A key as the core sends it with Shift held: Shift's own press, the key and
// then Shift's release.
void TypeShifted(Stage &stage, std::uint32_t keysym, const std::string &text) {
  constexpr std::uint32_t kShift = 0xffe1;
  Expect(stage.Core()
             .OnCore(worker_if::Key{kWindow, kShift, "", true})
             .has_value());
  Expect(stage.Core()
             .OnCore(worker_if::Key{kWindow, kShift, "", true, true})
             .has_value());
  Type(stage, keysym, text);
  Expect(stage.Core()
             .OnCore(worker_if::Key{kWindow, kShift, "", false})
             .has_value());
}

// Covers: toolkit-demo R34, R35, R71: what the smoke test's typing row does:
// a click in the field, `Hello`, Left twice and `X`, then a click in the
// digits field and `ab1`; the field holds `HelXlo`, the echo says so and the
// digits field holds `1`.
void TestTheSmokeTestsTypingLeavesTheFieldAndTheDigits(double scale) {
  constexpr std::uint32_t kLeftKey = 0xff51;
  Joined joined(scale);
  Stage &stage = joined.stage;
  joined.loop->Then([&joined, &stage] {
    const auto click = [&](const std::string &placeholder) {
      const solibre::display::RectF box = BoxOf(
          // jscpd:ignore-start (cases repeat their setup so each reads alone)
          DemoLayout(joined, {560, 640}), FieldNode(*joined.loop, placeholder));
      Expect(stage.Core().OnCore(worker_if::Focus{kWindow, true}).has_value());
      Expect(stage.Core()
                 .OnCore(At(worker_if::PointerKind::kPress, box))
                 .has_value());
      Expect(stage.Core()
                 .OnCore(At(worker_if::PointerKind::kRelease, box))
                 .has_value());
      // jscpd:ignore-end
    };
    click("Type something");
    TypeShifted(stage, 0x48, "H");
    Type(stage, 0x65, "e");
    Type(stage, 0x6c, "l");
    Type(stage, 0x6c, "l");
    Type(stage, 0x6f, "o");
    Type(stage, kLeftKey, "");
    Type(stage, kLeftKey, "");
    TypeShifted(stage, 0x58, "X");
    click("Digits only");
    Type(stage, 0x61, "a");
    Type(stage, 0x62, "b");
    // jscpd:ignore-start (cases repeat their setup so each reads alone)
    Type(stage, 0x31, "1");
  });
  Expect(joined.Run() == 1);
  Expect(joined.loop->Rejected().empty());
  Expect(TextOf(*joined.loop, FieldNode(*joined.loop, "Type something")) ==
         "HelXlo");
  // jscpd:ignore-end
  Expect(TextOf(*joined.loop, FieldNode(*joined.loop, "Digits only")) == "1");
  Expect(TextNode(*joined.loop, "You typed: HelXlo") != 0);
}

// Covers: toolkit-demo R30, R31, R34: keys that reach the worker within one
// frame interval of the demo's moving window edit the text the key before
// left, not the placeholder's layout, which is the field's only one before a
// frame: twenty letters, Left twice and `X` leave the text in order.
void TestTwentyLettersAndTwoLeftsWithinOneFrameIntervalKeepTheirOrder() {
  constexpr std::uint32_t kLeftKey = 0xff51;
  Joined joined(1);
  Stage &stage = joined.stage;
  joined.loop->Then([&joined, &stage] {
    const solibre::display::RectF box =
        BoxOf(DemoLayout(joined, {560, 640}),
              FieldNode(*joined.loop, "Type something"));
    Expect(stage.Core().OnCore(worker_if::Focus{kWindow, true}).has_value());
    Expect(stage.Core()
               .OnCore(At(worker_if::PointerKind::kPress, box))
               .has_value());
    Expect(stage.Core()
               .OnCore(At(worker_if::PointerKind::kRelease, box))
               .has_value());
    for (char letter = 'a'; letter < 'a' + 20; ++letter) {
      Type(stage, static_cast<std::uint32_t>(letter), std::string(1, letter));
    }
    Type(stage, kLeftKey, "");
    Type(stage, kLeftKey, "");
    Type(stage, 0x78, "x");
  });
  Expect(joined.Run() == 1);
  Expect(joined.loop->Rejected().empty());
  Expect(TextOf(*joined.loop, FieldNode(*joined.loop, "Type something")) ==
         "abcdefghijklmnopqrxst");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheFirstTransactionIsAcceptedAtBothScales();
  TestTheWorkerWantsTheRowsTheListShowsAndTheDemoBuildsThem();
  TestAClickOnFreezeMarksTheAppNotRespondingAndThenResponding();
  TestTheDemosBoxesAreThoseTheSmokeTestClicks();
  TestTypingLettersAndADigitInTheDigitsFieldLeavesTheDigit();
  TestTheSmokeTestsTypingLeavesTheFieldAndTheDigits(1);
  TestTheSmokeTestsTypingLeavesTheFieldAndTheDigits(2);
  TestTwentyLettersAndTwoLeftsWithinOneFrameIntervalKeepTheirOrder();
  TestTheDemoLightAndDarkMatchTheirReferences();
  TestTheDemoAtScaleTwoMatchesItsReference();
  TestTheNarrowDemoMatchesItsReferenceAndKeepsEachPartInItsBox();
  return check_status();
}
