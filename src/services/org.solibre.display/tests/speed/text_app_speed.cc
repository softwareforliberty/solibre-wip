// The audit's measurement of typing with the toolkit and the worker together
// (file-tracking Q5, text-editor Q3): an app's window over the `app` interface
// held in memory, the worker's core answering it in one process, every frame
// rasterised. Keys reach the worker as the system's do, and each is timed from
// its arrival to the next time the worker has nothing more to say, the frame
// showing it drawn, the toolkit's handling of it included; the toolkit's own
// share, which is its turn but for what the worker and the loopback take, is
// timed beside it.
//
// Three cases: a text field of 1,000 bytes with 200 keys at its end, a key and
// Backspace in turn so it stays within its 1,024 bytes; and a text area
// holding 128 MiB of prose, the last paragraph 1 MiB and neither side's layout
// of it made before Super+Down puts the caret in it, and one holding 128 MiB
// of short lines, each with the first frame after `SetText`, 200 keys typed at
// the end, and the Super+Down and Super+Up. Each first frame is the fastest of
// five runs after a warm-up. Each figure is printed with its target and limit,
// and the first key's and the maximum; one over its limit fails the run.
// `--quick` shrinks the texts to show that it runs; its figures are no
// measurement.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <print>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "../../../../libraries/org.solibre.toolkit/tests/region_click.h"
#include "api/core_access.h"
#include "protocol/worker.h"
#include "solibre/toolkit/button.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/text_area.h"
#include "solibre/toolkit/text_field.h"
#include "solibre/toolkit/types.h"
#include "speed_support.h"

// The sizes and targets are the spec's Q5.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace speed = solibre::display::testing::speed;
namespace worker_if = solibre::display::protocol::worker;
using solibre::toolkit::Align;
using solibre::toolkit::Button;
using solibre::toolkit::Column;
using solibre::toolkit::TextArea;
using solibre::toolkit::TextField;
using solibre::toolkit::detail::CoreAccess;
using solibre::toolkit::testing::Joined;
using solibre::toolkit::testing::Loopback;
using solibre::toolkit::testing::RegionClicked;
using solibre::toolkit::testing::StageOptions;
using speed::Check;
using speed::Clock;
using speed::kMiB;
using speed::Milliseconds;
using speed::P95;

constexpr std::uint32_t kWindow = 1;
constexpr double kScale = 2;
constexpr int kScreenWidth = 1280;
constexpr int kScreenHeight = 720;
constexpr int kWindowWidth = 700;
constexpr int kWindowHeight = 500;
constexpr std::size_t kKeys = 200;
constexpr std::size_t kFieldBytes = 1000;

// The keysyms the keys are.
constexpr std::uint32_t kLetterA = 0x61;
constexpr std::uint32_t kBackSpace = 0xff08;
constexpr std::uint32_t kDown = 0xff54;
constexpr std::uint32_t kUp = 0xff52;
constexpr std::uint32_t kEnd = 0xff57;
constexpr std::uint32_t kSuperLeft = 0xffeb;

// The targets, from Q5.
constexpr double kFirstFrameTargetMs = 100.0;
constexpr double kAreaKeyTargetMs = 33.0;
constexpr double kFieldKeyTargetMs = 16.7;
constexpr double kToolkitTargetMs = 1.0;

// The sizes of the texts: the spec's, or a few that only show it runs.
struct Sizes {
  std::size_t text_bytes;
  std::size_t long_paragraph;
};
constexpr Sizes kFull{.text_bytes = 128 * kMiB, .long_paragraph = kMiB};
constexpr Sizes kQuick{.text_bytes = 4 * kMiB,
                       .long_paragraph = std::size_t{64} * 1024};

// What each timed step took, by its group.
struct Figures {
  std::vector<double> frame_ms;
  std::vector<double> toolkit_ms;
};

// An app of one window, a text field or area and a button, over a worker, and
// the script of its keys. The steps run when the worker has nothing more to
// say, one after the other.
class Session {
 public:
  Session()
      : joined_(StageOptions{.scale = kScale,
                             .desktop = false,
                             .bundle = "",
                             .screen_width = kScreenWidth,
                             .screen_height = kScreenHeight}) {
    Loop().WhenIdle([this] { return joined_.stage.Settle(); });
    joined_.stage.KeepFrames();
    Loop().MeasureToolkitTime();
    auto window = joined_.application.CreateWindow(
        "Speed", {.width = kWindowWidth, .height = kWindowHeight});
    Check(window.has_value());
    auto content = window->get().SetContent(std::make_unique<Column>());
    Check(content.has_value());
    column_ = &content->get();
    Check(column_->SetAlign(Align::kStretch).has_value());
  }

  // Adds the text area that fills the window, in the theme's mono font.
  TextArea &AddArea() {
    auto added = column_->Add(std::make_unique<TextArea>(joined_.application));
    Check(added.has_value());
    TextArea &area = added->get();
    Check(area.SetFont("font.mono").has_value());
    Check(area.SetColour("text.body").has_value());
    Check(area.SetGrow(1).has_value());
    return area;
  }

  // Adds a text field of at most 1,024 code points.
  TextField &AddField() {
    auto added = column_->Add(std::make_unique<TextField>());
    Check(added.has_value());
    TextField &field = added->get();
    Check(field.SetMaxLength(1024).has_value());
    return field;
  }

  // Adds the button whose click runs, in a turn of the app, what `Click` is
  // given: the app's changes are sent at the end of a turn.
  void AddTrigger() {
    auto added = column_->Add(std::make_unique<Button>("Trigger"));
    Check(added.has_value());
    trigger_ = &added->get();
    trigger_->OnClicked([this] {
      const std::function<void()> act = std::move(pending_);
      pending_ = nullptr;
      if (act) {
        act();
      }
    });
  }

  // The worker reports a click on the trigger, and `act` runs in the turn.
  void Click(std::function<void()> act) {
    pending_ = std::move(act);
    joined_.stage.Output().ToApp(
        RegionClicked(kWindow, CoreAccess::StateOf(*trigger_).Id()));
  }

  // Queues `act`, which is not timed.
  void Untimed(std::function<void()> act) {
    Loop().Then([this, act = std::move(act)] {
      Finish();
      act();
    });
  }

  // Queues `act`, timed as a step of `group` until the next step begins.
  void Timed(const std::string &group, std::function<void()> act) {
    Loop().Then([this, group, act = std::move(act)] {
      Finish();
      open_ = group;
      toolkit_before_ = Loop().ToolkitNanoseconds();
      began_ = Clock::now();
      act();
    });
  }

  // Runs the script, which `Untimed` ends with a step of nothing.
  void Run() {
    Untimed([] {});
    Check(joined_.Run() == 1);
    Check(Loop().Rejected().empty());
  }

  // A key of the window's, pressed, or released when `pressed` is false.
  void Key(std::uint32_t keysym, std::string_view text = "",
           bool pressed = true) {
    Check(joined_.stage.Core()
              .OnCore(worker_if::Key{.window = kWindow,
                                     .keysym = keysym,
                                     .text = std::string(text),
                                     .pressed = pressed})
              .has_value());
  }

  // The window has the keyboard focus.
  void Focus() {
    Check(joined_.stage.Core()
              .OnCore(worker_if::Focus{.window = kWindow, .focused = true})
              .has_value());
  }

  // Super with `keysym`: pressed together, and let go.
  void SuperKey(std::uint32_t keysym) {
    Key(kSuperLeft);
    Key(keysym);
    Key(keysym, "", false);
    Key(kSuperLeft, "", false);
  }

  // What the worker's fake memory gives for a text area's text.
  void Say(std::shared_ptr<const std::string> text) {
    joined_.stage.Output().SayAreaTextShared(std::move(text));
  }

  [[nodiscard]] const std::map<std::string, Figures> &Results() const {
    return figures_;
  }

 private:
  [[nodiscard]] Loopback &Loop() const { return *joined_.loop; }

  // The step that was timed ends as the next begins.
  void Finish() {
    if (!open_) {
      return;
    }
    Figures &figures = figures_[*open_];
    figures.frame_ms.push_back(Milliseconds(Clock::now() - began_));
    figures.toolkit_ms.push_back(
        static_cast<double>(Loop().ToolkitNanoseconds() - toolkit_before_) /
        1e6);
    open_.reset();
  }

  Joined joined_;
  Column *column_ = nullptr;
  Button *trigger_ = nullptr;
  std::function<void()> pending_;
  std::map<std::string, Figures> figures_;
  std::optional<std::string> open_;
  Clock::time_point began_;
  std::int64_t toolkit_before_ = 0;
};

// Prints a figure and whether it fails.
bool Report(const std::string &what, const char *name, double value,
            double target) {
  return speed::ReportFigure("text-app-speed", what + " " + name, value,
                             target);
}

// The figures of a group: arrival to frame and the toolkit's share, each its
// p95 beside the first key's and the maximum.
bool ReportGroup(const std::string &what, const Figures &figures,
                 double frame_target) {
  const auto extremes = [&what](const char *name,
                                const std::vector<double> &samples) {
    std::println("text-app-speed: {} {} first {:.2f} ms, max {:.2f} ms", what,
                 name, samples.front(), *std::ranges::max_element(samples));
  };
  extremes("arrival to frame", figures.frame_ms);
  extremes("toolkit's handling", figures.toolkit_ms);
  bool over =
      Report(what, "arrival to frame p95", P95(figures.frame_ms), frame_target);
  over |= Report(what, "toolkit's handling p95", P95(figures.toolkit_ms),
                 kToolkitTargetMs);
  return over;
}

// 200 keys at the end of a field of 1,000 bytes, a key and Backspace in turn.
bool MeasureField() {
  Session session;
  TextField &field = session.AddField();
  session.AddTrigger();
  session.Click([&field] {
    Check(field.SetText(std::string(kFieldBytes, 'x')).has_value());
  });
  session.Untimed([&session] {
    session.Focus();
    session.Key(kEnd);
    session.Key(kEnd, "", false);
  });
  for (std::size_t i = 0; i < kKeys / 2; ++i) {
    // Each key was applied by the time the next comes.
    session.Timed("field keys", [&session, &field] {
      Check(field.Text().size() == kFieldBytes);
      session.Key(kLetterA, "a");
    });
    session.Timed("field keys", [&session, &field] {
      Check(field.Text().size() == kFieldBytes + 1);
      session.Key(kBackSpace);
    });
  }
  session.Run();
  return ReportGroup("field", session.Results().at("field keys"),
                     kFieldKeyTargetMs);
}

// The first frame after `SetText`, then Super+Down, 200 keys typed where the
// caret went, and Super+Up, in an area holding `text`.
bool MeasureArea(const std::string &name,
                 std::shared_ptr<const std::string> text) {
  // Each run of the first frame is a session of its own, with nothing of the
  // text laid out or shaped by an earlier one (R6).
  const speed::RepeatedTiming first_frame = speed::Repeat([&text] {
    Session fresh;
    TextArea &fresh_area = fresh.AddArea();
    fresh.AddTrigger();
    fresh.Say(text);
    fresh.Timed("first frame", [&fresh, &fresh_area, &text] {
      fresh.Click([&fresh_area, &text] {
        Check(fresh_area.SetText(*text).has_value());
      });
    });
    fresh.Run();
    return fresh.Results().at("first frame").frame_ms.front();
  });
  // The keys run in one more session, whose first frame is not timed.
  Session session;
  TextArea &area = session.AddArea();
  session.AddTrigger();
  session.Say(text);
  session.Untimed([&session, &area, &text] {
    session.Click([&area, &text] { Check(area.SetText(*text).has_value()); });
  });
  session.Untimed([&session] { session.Focus(); });
  session.Timed("keys", [&session] { session.SuperKey(kDown); });
  for (std::size_t i = 0; i < kKeys; ++i) {
    session.Timed("keys", [&session] { session.Key(kLetterA, "a"); });
  }
  session.Timed("keys", [&session] { session.SuperKey(kUp); });
  session.Untimed(
      [&area, &text] { Check(area.Text().Size() == text->size() + kKeys); });
  session.Run();
  const auto &results = session.Results();
  speed::ReportRuns("text-app-speed", name + " first frame after SetText",
                    first_frame);
  bool over = Report(name, "first frame after SetText", first_frame.Value(),
                     kFirstFrameTargetMs);
  over |= ReportGroup(name + " keys", results.at("keys"), kAreaKeyTargetMs);
  return over;
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char *const *argv) {
  // The one argument is read by its place, as the command line gives it.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
  const bool quick = argc > 1 && std::string_view(argv[1]) == "--quick";
  const Sizes sizes = quick ? kQuick : kFull;
  bool failed = MeasureField();
  std::println("text-app-speed: prose, its last paragraph {} bytes",
               sizes.long_paragraph);
  failed |=
      MeasureArea("prose", std::make_shared<const std::string>(speed::Prose(
                               sizes.text_bytes, sizes.long_paragraph,
                               sizes.text_bytes - sizes.long_paragraph)));
  std::println("text-app-speed: short lines");
  failed |= MeasureArea(
      "short lines",
      std::make_shared<const std::string>(speed::ShortLines(sizes.text_bytes)));
  return failed ? 1 : 0;
}
