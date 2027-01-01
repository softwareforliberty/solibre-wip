// Covers: basic-widgets R41
//
// The Windows & dialogs page's sections for the basic widgets, through the
// demo's window over a fake platform: what each dialog asks and what the page
// says of it.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/edit_field.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/harness.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/in_turns.h"
#include "../../../../libraries/org.solibre.toolkit/tests/fake_platform.h"
#include "core/demo_work.h"
#include "demo_probes.h"
#include "demo_rig.h"
#include "protocol/app.h"

namespace {

// jscpd:ignore-start (each test names the symbols it uses)
namespace app = solibre::display::protocol::app;
using solibre::demo::testing::ButtonWith;
using solibre::demo::testing::ClickOn;
using solibre::demo::testing::Demo;
using solibre::demo::testing::FakePlatform;
using solibre::demo::testing::kWindow;
using solibre::demo::testing::LastTextOf;
using solibre::demo::testing::Shown;
using solibre::demo::testing::TextNode;
using solibre::testing::Expect;
using solibre::toolkit::testing::Batch;
using solibre::toolkit::testing::EditField;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
using solibre::toolkit::testing::SubmitField;
// jscpd:ignore-end

constexpr std::size_t kWindows = 6;
// The dialog's window, the first after the demo's, and in it the field and the
// default button.
constexpr std::uint32_t kDialog = 2;
constexpr std::uint32_t kField = 3;
constexpr std::uint32_t kOk = 7;

// The button `title` of the page, found on a demo of its own: the node ids are
// the same in each.
std::uint32_t Button(const std::string &title) {
  Shown probe(kWindows);
  const std::uint32_t button = ButtonWith(probe.Platform(), title);
  Expect(button != 0);
  return button;
}

// A demo of the page after `times` clicks on the button `title`.
class Clicked {
 public:
  explicit Clicked(const std::string &title, int times = 1) {
    const std::uint32_t button = Button(title);
    Expect(demo_.window->ShowPage(kWindows).has_value());
    std::vector<Batch> clicks;
    clicks.reserve(static_cast<std::size_t>(times));
    for (int click = 0; click < times; ++click) {
      clicks.emplace_back(Messages(ClickOn(button)));
    }
    Expect(demo_.harness.Run(clicks) == 1);
  }

  [[nodiscard]] const FakePlatform &Platform() {
    return demo_.harness.Platform();
  }

 private:
  Demo demo_;
};

// Covers: basic-widgets R41: the Input dialog section's first button asks for a
// name, and its caption says none before an answer.
void TestShowInputDialogAsksForAName() {
  Clicked clicked("Show Input Dialog");

  const FakePlatform &seen = clicked.Platform();
  Expect(TextNode(seen, "Name: none") != 0);
  Expect(TextNode(seen, "What is your name?", kDialog) != 0);
}

// A demo that showed the dialog of the button `title`, in which `text` was then
// typed and Enter pressed.
class Typed {
 public:
  Typed(const std::string &title, const std::string &text) {
    const std::uint32_t show = Button(title);
    Expect(demo_.window->ShowPage(kWindows).has_value());
    // The dialog is made by the first wait's click, so the typing is later.
    InTurns(
        demo_.harness,
        {[] {}, [] {},
         [this, text] { EditField(demo_.harness, kDialog, kField, "", text); },
         [this] { SubmitField(demo_.harness, kDialog, kField); }, [] {}},
        {Messages(ClickOn(show))});
    Expect(demo_.harness.Run() == 1);
  }

  [[nodiscard]] const FakePlatform &Platform() {
    return demo_.harness.Platform();
  }

 private:
  Demo demo_;
};

// Whether the dialog's default button was last sent enabled.
bool OkIsEnabled(const FakePlatform &platform) {
  bool enabled = false;
  for (const auto &set : SentOf<app::SetButton>(platform)) {
    if (set.window == kDialog && set.node == kOk) {
      enabled = set.item.enabled;
    }
  }
  return enabled;
}

// The text the caption that says `before` was last given.
std::string CaptionAfter(Typed &typed, const std::string &before) {
  Shown probe(kWindows);
  return LastTextOf(typed.Platform(), TextNode(probe.Platform(), before));
}

// Covers: basic-widgets R41: the caption says the name the user answered.
void TestTheCaptionSaysTheNameAnswered() {
  Typed typed("Show Input Dialog", "Ada");

  Expect(CaptionAfter(typed, "Name: none") == "Name: Ada");
}

// Covers: basic-widgets R41: the button raises its dialog while it is open,
// rather than showing a second one.
void TestTheButtonRaisesItsOpenDialog() {
  Clicked clicked("Show Input Dialog", 2);

  const FakePlatform &seen = clicked.Platform();
  Expect(SentOf<app::CreateWindow>(seen).size() == 2);
  Expect(SentOf<app::RaiseWindow>(seen).size() == 1);
}

// Covers: basic-widgets R41: the checked dialog answers with a number, which
// its own caption says.
void TestTheCheckedDialogAnswersWithDigits() {
  Typed typed("Show Checked Input Dialog", "42");

  Expect(CaptionAfter(typed, "Number: none") == "Number: 42");
}

// Covers: basic-widgets R41: it takes only ASCII digits, at least one, so
// other text and none at all disable the default button, and Enter answers
// nothing.
void TestTheCheckedDialogTakesOnlyDigits() {
  for (const char *text : {"4a", ""}) {
    Typed typed("Show Checked Input Dialog", text);

    Expect(!OkIsEnabled(typed.Platform()), text);
    Expect(CaptionAfter(typed, "Number: none") == "Number: none", text);
  }
}

// The window the demo made last.
app::CreateWindow LastWindow(const FakePlatform &platform) {
  const auto made = SentOf<app::CreateWindow>(platform);
  if (made.empty()) {
    return {};
  }
  // Each is listed with its menu's entries, which this leaves behind.
  const app::CreateWindow &last = made.back();
  return last;
}

// Covers: basic-widgets R41: the Progress dialog section's captions say none
// before its buttons show a dialog, `Copying`, which starts at nothing.
void TestShowCloseableProgressDialogStartsTheCopying() {
  Shown probe(kWindows);
  Expect(TextNode(probe.Platform(), "Copying: none") != 0);
  Expect(TextNode(probe.Platform(), "Updating: none") != 0);

  Clicked clicked("Show Closeable Progress Dialog");

  const FakePlatform &seen = clicked.Platform();
  Expect(LastWindow(seen).title == "Copying");
  // Its close button, as a closeable dialog has.
  Expect(LastWindow(seen).buttons == 1);
  Expect(TextNode(seen, "0%", kDialog) != 0);
}

// What happens to a demo showing the page, a turn at a time: the display's
// messages, and the ticks of the pretend work.
class Script {
 public:
  void Click(std::uint32_t node) { Send(Messages(ClickOn(node))); }
  void Send(const Batch &batch) {
    ticks_.push_back(false);
    later_.push_back(batch);
  }
  // Lets `count` steps of the work's time pass, a turn for each.
  void Pass(int count) {
    for (int tick = 0; tick < count; ++tick) {
      ticks_.push_back(true);
      later_.emplace_back(Messages());
    }
  }

  // Runs the script on `demo`, with the page shown, and gives what it sent.
  const FakePlatform &Run(Demo &demo) {
    Expect(demo.window->ShowPage(kWindows).has_value());
    FakePlatform *const platform = &demo.harness.Platform();
    std::vector<std::function<void()>> turns;
    turns.reserve(ticks_.size());
    for (const bool tick : ticks_) {
      turns.emplace_back([platform, tick] {
        if (tick) {
          platform->Advance(solibre::demo::DemoWork::kStep);
        }
      });
    }
    InTurns(demo.harness, std::move(turns), later_);
    Expect(demo.harness.Run() == 1);
    return *platform;
  }

 private:
  std::vector<bool> ticks_;
  std::vector<Batch> later_;
};

// The node of the caption that says `before`, on a demo that has done nothing.
std::uint32_t Caption(const std::string &before) {
  Shown probe(kWindows);
  const std::uint32_t caption = TextNode(probe.Platform(), before);
  Expect(caption != 0);
  return caption;
}

// Covers: basic-widgets R41: closing the closeable dialog leaves the work
// going, and its button shows it again at what the work has come to.
void TestClosingTheCopyingLeavesItGoing() {
  const std::uint32_t show = Button("Show Closeable Progress Dialog");
  const std::uint32_t caption = Caption("Copying: none");
  Script script;
  script.Click(show);
  script.Pass(40);
  script.Send(Messages(app::Close{kDialog}));
  script.Pass(10);
  script.Click(show);

  Demo demo;
  const FakePlatform &seen = script.Run(demo);

  Expect(LastTextOf(seen, caption) == "Copying: 50%");
  Expect(SentOf<app::CreateWindow>(seen).size() == 3);
  Expect(TextNode(seen, "50%", kDialog + 1) != 0);
}

// The button `title` of the dialog of the button `show`, found on a demo of its
// own; 0 when the dialog has none.
std::uint32_t DialogButton(const std::string &show, const std::string &title) {
  Clicked clicked(show);
  for (const auto &set : SentOf<app::SetButton>(clicked.Platform())) {
    if (set.window == kDialog && set.item.label == title) {
      return set.node;
    }
  }
  return 0;
}

// The copying, canceled 30 steps in: the script of it, and the nodes of its
// `Cancel` button and of the caption.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Canceled {
  Canceled() {
    const std::string title = "Show Closeable Progress Dialog";
    show = Button(title);
    cancel = DialogButton(title, "Cancel");
    caption = Caption("Copying: none");
    script.Click(show);
    script.Pass(30);
    script.Send(Messages(app::Region{.window = kDialog,
                                     .region = cancel,
                                     .kind = app::RegionKind::kClicked,
                                     .count = 1}));
  }

  std::uint32_t show = 0;
  std::uint32_t cancel = 0;
  std::uint32_t caption = 0;
  Script script;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

// Covers: basic-widgets R41: `Cancel` stops the work, and the dialog says so
// and stays.
void TestCancelStopsTheCopying() {
  Canceled canceled;
  canceled.script.Pass(10);

  Demo demo;
  const FakePlatform &seen = canceled.script.Run(demo);

  Expect(canceled.cancel != 0);
  Expect(LastTextOf(seen, canceled.caption) == "Copying: canceled");
  Expect(TextNode(seen, "Canceled", kDialog) != 0);
  Expect(TextNode(seen, "40%", kDialog) == 0);
  Expect(SentOf<app::DestroyWindow>(seen).empty());
}

// Covers: basic-widgets R41: after a cancel and a close, the button starts the
// work afresh from nothing, with `Cancel` enabled.
void TestAfterACancelTheButtonStartsAfresh() {
  Canceled canceled;
  canceled.script.Send(Messages(app::Close{kDialog}));
  canceled.script.Click(canceled.show);
  canceled.script.Pass(10);

  Demo demo;
  const FakePlatform &seen = canceled.script.Run(demo);

  Expect(LastTextOf(seen, canceled.caption) == "Copying: 10%");
  Expect(TextNode(seen, "0%", kDialog + 1) != 0);
  bool enabled = false;
  for (const auto &set : SentOf<app::SetButton>(seen)) {
    if (set.window == kDialog + 1 && set.node == canceled.cancel) {
      enabled = set.item.enabled;
    }
  }
  Expect(enabled);
}

// Covers: basic-widgets R41: at 100% the dialog closes, and the button then
// starts the work afresh.
void TestTheCopyingClosesAtTheEndAndStartsAfresh() {
  const std::uint32_t show = Button("Show Closeable Progress Dialog");
  const std::uint32_t caption = Caption("Copying: none");
  Script script;
  script.Click(show);
  script.Pass(100);
  Demo finished;
  const FakePlatform &ended = script.Run(finished);

  Expect(LastTextOf(ended, caption) == "Copying: finished");
  Expect(SentOf<app::DestroyWindow>(ended).size() == 1);

  // A script's messages are read once, so the longer run is a new one.
  Script longer;
  longer.Click(show);
  longer.Pass(100);
  longer.Click(show);
  Demo again;
  const FakePlatform &seen = longer.Run(again);

  Expect(LastTextOf(seen, caption) == "Copying: 0%");
  Expect(TextNode(seen, "0%", kDialog + 1) != 0);
}

// Covers: basic-widgets R41: the locked dialog, `Updating`, has no `Cancel`,
// counts to one place, and its 5 seconds end with the dialog closed.
void TestTheLockedDialogCountsTheUpdating() {
  const std::string title = "Show Locked Progress Dialog";
  const std::uint32_t show = Button(title);
  const std::uint32_t caption = Caption("Updating: none");
  Script script;
  script.Click(show);
  script.Pass(25);
  Demo halfway;
  const FakePlatform &seen = script.Run(halfway);

  Expect(LastWindow(seen).title == "Updating");
  // Nor a close button, being locked.
  Expect(LastWindow(seen).buttons == 0);
  Expect(DialogButton(title, "Cancel") == 0);
  Expect(LastTextOf(seen, caption) == "Updating: 50%");
  Expect(TextNode(seen, "50.0%", kDialog) != 0);

  Script longer;
  longer.Click(show);
  longer.Pass(50);
  Demo whole;
  const FakePlatform &ended = longer.Run(whole);
  Expect(LastTextOf(ended, caption) == "Updating: finished");
  Expect(SentOf<app::DestroyWindow>(ended).size() == 1);
}

// Covers: basic-widgets R41: each progress button raises its dialog while it
// is open, rather than showing a second one.
void TestAProgressButtonRaisesItsOpenDialog() {
  for (const char *title :
       {"Show Closeable Progress Dialog", "Show Locked Progress Dialog"}) {
    Clicked clicked(title, 2);

    const FakePlatform &seen = clicked.Platform();
    Expect(SentOf<app::CreateWindow>(seen).size() == 2, title);
    Expect(SentOf<app::RaiseWindow>(seen).size() == 1, title);
  }
}

// Covers: basic-widgets R41: it raises it after `Cancel` too, while the dialog
// that says so is still open.
void TestAfterACancelTheButtonRaisesTheOpenDialog() {
  Canceled canceled;
  canceled.script.Click(canceled.show);

  Demo demo;
  const FakePlatform &seen = canceled.script.Run(demo);

  Expect(SentOf<app::CreateWindow>(seen).size() == 2);
  Expect(SentOf<app::RaiseWindow>(seen).size() == 1);
}

// Covers: basic-widgets R41: closing the demo's window ends both works, and
// neither timer does anything more.
void TestClosingTheDemosWindowEndsBothWorks() {
  const std::uint32_t copy = Button("Show Closeable Progress Dialog");
  const std::uint32_t update = Button("Show Locked Progress Dialog");
  const std::uint32_t copying = Caption("Copying: none");
  const std::uint32_t updating = Caption("Updating: none");
  Script script;
  script.Click(copy);
  script.Click(update);
  script.Pass(10);
  script.Send(Messages(app::Close{kWindow}));
  script.Pass(20);

  Demo demo;
  const FakePlatform &seen = script.Run(demo);

  Expect(LastTextOf(seen, copying) == "Copying: 10%");
  Expect(LastTextOf(seen, updating) == "Updating: 20%");
  // No work waits for another step: the loop's last wait has no deadline.
  Expect(!seen.deadlines.back().has_value());
}

}  // namespace

int main() {
  TestTheLockedDialogCountsTheUpdating();
  TestClosingTheDemosWindowEndsBothWorks();
  TestAfterACancelTheButtonStartsAfresh();
  TestTheCopyingClosesAtTheEndAndStartsAfresh();
  TestCancelStopsTheCopying();
  TestClosingTheCopyingLeavesItGoing();
  TestShowCloseableProgressDialogStartsTheCopying();
  TestShowInputDialogAsksForAName();
  TestTheCaptionSaysTheNameAnswered();
  TestTheButtonRaisesItsOpenDialog();
  TestAProgressButtonRaisesItsOpenDialog();
  TestAfterACancelTheButtonRaisesTheOpenDialog();
  TestTheCheckedDialogAnswersWithDigits();
  TestTheCheckedDialogTakesOnlyDigits();
  return check_status();
}
