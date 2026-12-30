// Covers: scene-workers R5, R23, R28, R33; system-settings R7, R28;
// toolkit-parts R31, R32
//
// The handshake of a core channel: `hello`, `start` on the first channel
// alone, the theme read through the port, and exactly as many fonts as the
// theme names files.
#include "core/core_session.h"

// jscpd:ignore-start (each test names the headers and symbols it uses)
#include <unistd.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "core/worker_output.h"
// jscpd:ignore-end
#include "drawing/theme.h"
#include "fake_output.h"
#include "kit/unique_fd.h"
#include "protocol/worker.h"

// The numbers are the sample theme's and the cases' descriptors.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::CoreHandshake;
using solibre::display::CoreSession;
using solibre::display::Variant;
using solibre::display::WorkerOutput;
using solibre::display::protocol::worker::FromCore;
using solibre::kit::UniqueFd;
using solibre::testing::Expect;
namespace worker = solibre::display::protocol::worker;

using solibre::display::testing::FakeWorkerOutput;
using FakeOutput = FakeWorkerOutput;

FromCore Hello(std::uint16_t low = 11, std::uint16_t high = 11) {
  return worker::Hello{.min_version = low, .max_version = high};
}
FromCore Start(std::uint32_t session = 3) {
  return worker::Start{.session = session, .desktop = false, .bundle = ""};
}

// The sample theme names three font files.
FromCore Theme(std::uint8_t fonts = 3, std::uint32_t scale = 384,
               worker::ThemeVariant variant = worker::ThemeVariant::kDark) {
  worker::Theme message;
  message.text.bytes = 123;
  message.variant = variant;
  message.scale = scale;
  message.fonts = fonts;
  return message;
}

// A font message holding a descriptor of its own.
FromCore Font(int *descriptor = nullptr) {
  worker::Font message;
  message.font = UniqueFd(::dup(1));
  if (descriptor != nullptr) {
    *descriptor = message.font.Get();
  }
  return message;
}

// What the session says of a message: `more`, `done` or its problem.
std::string Says(CoreSession &session, FromCore message) {
  const auto step = session.OnMessage(std::move(message));
  if (!step) {
    return step.error();
  }
  return step->has_value() ? "done" : "more";
}

// The session takes each message and wants another.
template <typename... Messages>
void ExpectMore(CoreSession &session, Messages &&...messages) {
  (Expect(Says(session, std::forward<Messages>(messages)) == "more"), ...);
}

void TestAFirstChannelIsHelloStartThemeAndItsFonts() {
  FakeOutput output;
  CoreSession session(output, true);
  Expect(!session.Session().has_value());
  ExpectMore(session, Hello(), Start(3));
  Expect(session.Session() == std::optional<std::uint32_t>(3));
  ExpectMore(session, Theme(), Font(), Font());
  Expect(Says(session, Font()) == "done");
  Expect(output.Maps() == 1);
}

// Runs a handshake of a reconnect to its end, giving the font descriptors it
// sent in `sent`, and what it handed over (empty when it didn't).
CoreHandshake Handshake(WorkerOutput &output, FromCore theme,
                        std::vector<int> &sent) {
  CoreSession session(output, false);
  Expect(session.OnMessage(Hello()).has_value());
  Expect(session.OnMessage(std::move(theme)).has_value());
  CoreHandshake handed;
  for (int i = 0; i < 3; ++i) {
    int descriptor = -1;
    std::optional<CoreHandshake> done =
        session.OnMessage(Font(&descriptor)).value_or(std::nullopt);
    sent.push_back(descriptor);
    if (done.has_value()) {
      handed = *std::move(done);
    }
  }
  return handed;
}

void TestTheHandshakeGivesTheThemeTheVariantAndTheScale() {
  FakeOutput output;
  std::vector<int> sent;
  const CoreHandshake handed = Handshake(output, Theme(3, 384), sent);
  Expect(handed.variant == Variant::kDark);
  Expect(handed.scale == 1.5);
  // The sample's title, body and window title, the desktop's two menu fonts,
  // the mono one and the heading.
  Expect(handed.theme.fonts.size() == 7);
}

void TestTheHandshakeGivesTheFontsInTheOrderTheyCame() {
  FakeOutput output;
  std::vector<int> sent;
  const CoreHandshake handed = Handshake(output, Theme(3, 384), sent);
  Expect(sent.size() == 3);
  Expect(handed.fonts.size() == 3);
  const std::size_t count = std::min(sent.size(), handed.fonts.size());
  for (std::size_t i = 0; i < count; ++i) {
    Expect(handed.fonts.at(i).Get() == sent.at(i));
  }
}

void TestTheThemeTextComesThroughThePortWithItsStatedSize() {
  FakeOutput output;
  CoreSession session(output, false);
  ExpectMore(session, Hello(), Theme());
  Expect(output.SeenBytes() == 123);
}

void TestALightVariantAndAScaleOfOneAreRead() {
  FakeOutput output;
  std::vector<int> sent;
  const CoreHandshake handed =
      Handshake(output, Theme(3, 256, worker::ThemeVariant::kLight), sent);
  Expect(handed.variant == Variant::kLight);
  Expect(handed.scale == 1);
}

// The last font, which ends the handshake; the handshake it gives.
CoreHandshake FinishWithTheLastFont(CoreSession &session) {
  std::optional<CoreHandshake> done =
      session.OnMessage(Font()).value_or(std::nullopt);
  Expect(done.has_value());
  return done ? *std::move(done) : CoreHandshake{};
}

// The desktop's flag, the bundle's path and the screen's size, which `start`
// and `screen` give before the theme (desktop R34, R42).
void TestTheHandshakeGivesTheDesktopFlagTheBundleAndTheScreen() {
  FakeOutput output;
  CoreSession session(output, true);
  ExpectMore(session, Hello(),
             worker::Start{
                 .session = 3, .desktop = true, .bundle = "/bundles/desktop"},
             worker::Screen{.width = 1920, .height = 1080}, Theme(), Font(),
             Font());
  const CoreHandshake handed = FinishWithTheLastFont(session);
  Expect(handed.desktop);
  Expect(handed.bundle == "/bundles/desktop");
  Expect(handed.screen_width == 1920 && handed.screen_height == 1080);
}

// Covers: text-editor R14: `start`'s `opening` reaches the worker.
void TestTheHandshakeGivesWhetherAnOpenWaitsForTheStart() {
  FakeOutput output;
  CoreSession session(output, true);
  ExpectMore(session, Hello(),
             worker::Start{
                 .session = 3, .desktop = false, .bundle = "", .opening = true},
             Theme(), Font(), Font());
  Expect(FinishWithTheLastFont(session).opening);
  CoreSession other(output, true);
  ExpectMore(other, Hello(), Start(3), Theme(), Font(), Font());
  Expect(!FinishWithTheLastFont(other).opening);
}

// Covers: system-settings R7, R28: `start`'s `theme` reaches the worker.
void TestTheHandshakeGivesWhetherTheStartHeldTheThemeRight() {
  FakeOutput output;
  CoreSession session(output, true);
  ExpectMore(session, Hello(),
             worker::Start{.session = 3,
                           .desktop = false,
                           .bundle = "",
                           .opening = false,
                           .theme = true},
             Theme(), Font(), Font());
  Expect(FinishWithTheLastFont(session).theme_right);
  CoreSession other(output, true);
  ExpectMore(other, Hello(), Start(3), Theme(), Font(), Font());
  Expect(!FinishWithTheLastFont(other).theme_right);
}

// Covers: toolkit-parts R31, R32: `start`'s `about` reaches the worker.
void TestTheHandshakeGivesTheAboutValuesOfTheStart() {
  FakeOutput output;
  CoreSession session(output, true);
  worker::AboutValues about;
  about.name = "Files";
  about.id = "org.solibre.files";
  about.version = "1.2";
  ExpectMore(session, Hello(),
             worker::Start{.session = 3,
                           .desktop = false,
                           .bundle = "",
                           .opening = false,
                           .theme = false,
                           .about = about},
             Theme(), Font(), Font());
  const CoreHandshake handed = FinishWithTheLastFont(session);
  Expect(handed.about.name == "Files" && handed.about.version == "1.2");
  Expect(handed.about.id == "org.solibre.files" &&
         handed.about.credits.empty());
}

void TestAnAppThatIsNotTheDesktopHasNoScreenUntilOneComes() {
  FakeOutput output;
  CoreSession session(output, true);
  ExpectMore(session, Hello(), Start(3), Theme(), Font(), Font());
  const CoreHandshake handed = FinishWithTheLastFont(session);
  Expect(!handed.desktop && handed.bundle.empty());
  Expect(handed.screen_width == 0 && handed.screen_height == 0);
}

void TestAScreenBeforeTheStartOrAfterTheThemeIsAProblem() {
  FakeOutput output;
  CoreSession session(output, true);
  ExpectMore(session, Hello());
  Expect(Says(session, worker::Screen{.width = 1, .height = 1}) ==
         "expected start");
  ExpectMore(session, Start(3), Theme());
  Expect(Says(session, worker::Screen{.width = 1, .height = 1}) ==
         "expected font");
}

void TestAReconnectHasNoStart() {
  FakeOutput output;
  CoreSession session(output, false);
  ExpectMore(session, Hello(), Theme(), Font(), Font());
  Expect(Says(session, Font()) == "done");
  Expect(!session.Session().has_value());
}

void TestAStartOnAReconnectIsAProblem() {
  FakeOutput output;
  CoreSession session(output, false);
  ExpectMore(session, Hello());
  Expect(Says(session, Start()) == "expected theme");
}

void TestTheFirstMessageHasToBeAHello() {
  FakeOutput output;
  CoreSession session(output, true);
  Expect(Says(session, Start()) == "expected hello");
  Expect(Says(session, Theme()) == "expected hello");
  Expect(Says(session, Font()) == "expected hello");
}

void TestAHelloWithNoCommonVersionIsAProblem() {
  FakeOutput output;
  CoreSession session(output, true);
  Expect(Says(session, Hello(12, 13)) == "no common version");
}

void TestASecondHelloIsAProblem() {
  FakeOutput output;
  CoreSession session(output, true);
  ExpectMore(session, Hello());
  Expect(Says(session, Hello()) == "unexpected hello");
}

void TestTheFirstChannelNeedsItsStartBeforeTheTheme() {
  FakeOutput output;
  CoreSession session(output, true);
  ExpectMore(session, Hello());
  Expect(Says(session, Theme()) == "expected start");
  Expect(Says(session, Font()) == "expected start");
  Expect(output.Maps() == 0);
}

void TestAThemeIsNeededBeforeAnyFont() {
  FakeOutput output;
  CoreSession session(output, true);
  ExpectMore(session, Hello(), Start());
  Expect(Says(session, Font()) == "expected theme");
  Expect(Says(session, worker::Sync{1}) == "expected theme");
}

void TestAStartTwiceIsAProblem() {
  FakeOutput output;
  CoreSession session(output, true);
  ExpectMore(session, Hello(), Start());
  Expect(Says(session, Start()) == "expected theme");
}

void TestAnotherMessageWhileFontsAreWantedIsAProblem() {
  FakeOutput output;
  CoreSession session(output, false);
  ExpectMore(session, Hello(), Theme(), Font());
  Expect(Says(session, worker::Sync{1}) == "expected font");
  Expect(Says(session, Theme()) == "expected font");
}

void TestAMessageAfterTheLastFontIsNotTheSessions() {
  FakeOutput output;
  CoreSession session(output, false);
  ExpectMore(session, Hello(), Theme());
  for (int i = 0; i < 3; ++i) {
    Expect(session.OnMessage(Font()).has_value());
  }
  Expect(Says(session, Font()) == "unexpected message");
  Expect(Says(session, Theme()) == "unexpected message");
}

void TestAThemeThatCannotBeMappedIsAProblemOfTheTheme() {
  FakeOutput output;
  output.FailMap("not sealed");
  CoreSession session(output, false);
  ExpectMore(session, Hello());
  Expect(Says(session, Theme()) == "theme: not sealed");
}

void TestAThemeThatCannotBeParsedIsAProblemOfTheTheme() {
  FakeOutput output;
  output.Say("shadow \"x\" 1\n");
  CoreSession session(output, false);
  ExpectMore(session, Hello());
  Expect(Says(session, Theme()).starts_with("theme: node 1: malformed node"));
}

void TestAThemeOverTheLimitIsAProblemOfTheTheme() {
  FakeOutput output;
  output.Say(std::string(65537, ' '));
  CoreSession session(output, false);
  ExpectMore(session, Hello());
  Expect(Says(session, Theme()) == "theme: too large");
}

void TestTheFontsCountHasToBeTheNumberOfFilesTheThemeNames() {
  FakeOutput output;
  CoreSession fewer(output, false);
  Expect(Says(fewer, Hello()) == "more");
  Expect(Says(fewer, Theme(2)) == "theme says 2 fonts but names 3 files");
  CoreSession more(output, false);
  Expect(Says(more, Hello()) == "more");
  Expect(Says(more, Theme(4)) == "theme says 4 fonts but names 3 files");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheHandshakeGivesTheAboutValuesOfTheStart();
  TestAFirstChannelIsHelloStartThemeAndItsFonts();
  TestTheHandshakeGivesTheThemeTheVariantAndTheScale();
  TestTheHandshakeGivesTheFontsInTheOrderTheyCame();
  TestTheThemeTextComesThroughThePortWithItsStatedSize();
  TestALightVariantAndAScaleOfOneAreRead();
  TestAReconnectHasNoStart();
  TestAStartOnAReconnectIsAProblem();
  TestTheHandshakeGivesTheDesktopFlagTheBundleAndTheScreen();
  TestTheHandshakeGivesWhetherAnOpenWaitsForTheStart();
  TestTheHandshakeGivesWhetherTheStartHeldTheThemeRight();
  TestAnAppThatIsNotTheDesktopHasNoScreenUntilOneComes();
  TestAScreenBeforeTheStartOrAfterTheThemeIsAProblem();
  TestTheFirstMessageHasToBeAHello();
  TestAHelloWithNoCommonVersionIsAProblem();
  TestASecondHelloIsAProblem();
  TestTheFirstChannelNeedsItsStartBeforeTheTheme();
  TestAThemeIsNeededBeforeAnyFont();
  TestAStartTwiceIsAProblem();
  TestAnotherMessageWhileFontsAreWantedIsAProblem();
  TestAMessageAfterTheLastFontIsNotTheSessions();
  TestAThemeThatCannotBeMappedIsAProblemOfTheTheme();
  TestAThemeThatCannotBeParsedIsAProblemOfTheTheme();
  TestAThemeOverTheLimitIsAProblemOfTheTheme();
  TestTheFontsCountHasToBeTheNumberOfFilesTheThemeNames();
  return check_status();
}
