// Covers: basic-widgets R41
//
// The Windows & dialogs page's sections for the basic widgets, through the
// demo's window over a fake platform: what each dialog asks and what the page
// says of it.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/edit_field.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/harness.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/in_turns.h"
#include "../../../../libraries/org.solibre.toolkit/tests/fake_platform.h"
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

}  // namespace

int main() {
  TestShowInputDialogAsksForAName();
  TestTheCaptionSaysTheNameAnswered();
  TestTheButtonRaisesItsOpenDialog();
  TestTheCheckedDialogAnswersWithDigits();
  TestTheCheckedDialogTakesOnlyDigits();
  return check_status();
}
