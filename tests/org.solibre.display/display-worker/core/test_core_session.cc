// Covers: scene-workers R5, R23, R28, R33
//
// The handshake of a core channel: `hello`, `start` on the first channel
// alone, the theme read through the port, and exactly as many fonts as the
// theme names files.
#include "core/core_session.h"

#include <unistd.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../support/check.h"
#include "../../drawing/fixtures.h"
#include "../../expect.h"
#include "core/worker_output.h"
#include "drawing/theme.h"
#include "protocol/worker.h"
#include "shared/unique_fd.h"

// The numbers are the sample theme's and the cases' descriptors.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::CoreHandshake;
using solibre::display::CoreSession;
using solibre::display::UniqueFd;
using solibre::display::Variant;
using solibre::display::WorkerOutput;
using solibre::display::protocol::worker::FromCore;
using solibre::display::testing::Expect;
namespace worker = solibre::display::protocol::worker;

// A port that gives the text it is told to, or a problem.
class FakeOutput final : public WorkerOutput {
 public:
  std::expected<std::string, std::string> MapText(
      worker::Memfd &&text) override {
    ++maps_;
    seen_bytes_ = worker::Memfd(std::move(text)).bytes;
    if (!problem_.empty()) {
      return std::unexpected(problem_);
    }
    return text_;
  }

  void Say(std::string text) { text_ = std::move(text); }
  void Fail(std::string problem) { problem_ = std::move(problem); }
  [[nodiscard]] int Maps() const { return maps_; }
  [[nodiscard]] std::uint32_t SeenBytes() const { return seen_bytes_; }

 private:
  std::string text_ = solibre::display::testing::SampleThemeText();
  std::string problem_;
  int maps_ = 0;
  std::uint32_t seen_bytes_ = 0;
};

FromCore Hello(std::uint16_t low = 1, std::uint16_t high = 1) {
  return worker::Hello{low, high};
}
FromCore Start(std::uint32_t session = 3) { return worker::Start{session}; }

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

void TestAFirstChannelIsHelloStartThemeAndItsFonts() {
  FakeOutput output;
  CoreSession session(output, true);
  Expect(!session.Session().has_value());
  Expect(Says(session, Hello()) == "more");
  Expect(Says(session, Start(3)) == "more");
  Expect(session.Session() == std::optional<std::uint32_t>(3));
  Expect(Says(session, Theme()) == "more");
  Expect(Says(session, Font()) == "more");
  Expect(Says(session, Font()) == "more");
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
  Expect(handed.theme.fonts.size() == 3);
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
  Expect(Says(session, Hello()) == "more");
  Expect(Says(session, Theme()) == "more");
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

void TestAReconnectHasNoStart() {
  FakeOutput output;
  CoreSession session(output, false);
  Expect(Says(session, Hello()) == "more");
  Expect(Says(session, Theme()) == "more");
  Expect(Says(session, Font()) == "more");
  Expect(Says(session, Font()) == "more");
  Expect(Says(session, Font()) == "done");
  Expect(!session.Session().has_value());
}

void TestAStartOnAReconnectIsAProblem() {
  FakeOutput output;
  CoreSession session(output, false);
  Expect(Says(session, Hello()) == "more");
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
  Expect(Says(session, Hello(2, 4)) == "no common version");
}

void TestASecondHelloIsAProblem() {
  FakeOutput output;
  CoreSession session(output, true);
  Expect(Says(session, Hello()) == "more");
  Expect(Says(session, Hello()) == "unexpected hello");
}

void TestTheFirstChannelNeedsItsStartBeforeTheTheme() {
  FakeOutput output;
  CoreSession session(output, true);
  Expect(Says(session, Hello()) == "more");
  Expect(Says(session, Theme()) == "expected start");
  Expect(Says(session, Font()) == "expected start");
  Expect(output.Maps() == 0);
}

void TestAThemeIsNeededBeforeAnyFont() {
  FakeOutput output;
  CoreSession session(output, true);
  Expect(Says(session, Hello()) == "more");
  Expect(Says(session, Start()) == "more");
  Expect(Says(session, Font()) == "expected theme");
  Expect(Says(session, worker::Sync{1}) == "expected theme");
}

void TestAStartTwiceIsAProblem() {
  FakeOutput output;
  CoreSession session(output, true);
  Expect(Says(session, Hello()) == "more");
  Expect(Says(session, Start()) == "more");
  Expect(Says(session, Start()) == "expected theme");
}

void TestAnotherMessageWhileFontsAreWantedIsAProblem() {
  FakeOutput output;
  CoreSession session(output, false);
  Expect(Says(session, Hello()) == "more");
  Expect(Says(session, Theme()) == "more");
  Expect(Says(session, Font()) == "more");
  Expect(Says(session, worker::Sync{1}) == "expected font");
  Expect(Says(session, Theme()) == "expected font");
}

void TestAMessageAfterTheLastFontIsNotTheSessions() {
  FakeOutput output;
  CoreSession session(output, false);
  Expect(Says(session, Hello()) == "more");
  Expect(Says(session, Theme()) == "more");
  for (int i = 0; i < 3; ++i) {
    Expect(session.OnMessage(Font()).has_value());
  }
  Expect(Says(session, Font()) == "unexpected message");
  Expect(Says(session, Theme()) == "unexpected message");
}

void TestAThemeThatCannotBeMappedIsAProblemOfTheTheme() {
  FakeOutput output;
  output.Fail("not sealed");
  CoreSession session(output, false);
  Expect(Says(session, Hello()) == "more");
  Expect(Says(session, Theme()) == "theme: not sealed");
}

void TestAThemeThatCannotBeParsedIsAProblemOfTheTheme() {
  FakeOutput output;
  output.Say("shadow \"x\" 1\n");
  CoreSession session(output, false);
  Expect(Says(session, Hello()) == "more");
  Expect(Says(session, Theme()).starts_with("theme: node 1: malformed node"));
}

void TestAThemeOverTheLimitIsAProblemOfTheTheme() {
  FakeOutput output;
  output.Say(std::string(65537, ' '));
  CoreSession session(output, false);
  Expect(Says(session, Hello()) == "more");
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
  TestAFirstChannelIsHelloStartThemeAndItsFonts();
  TestTheHandshakeGivesTheThemeTheVariantAndTheScale();
  TestTheHandshakeGivesTheFontsInTheOrderTheyCame();
  TestTheThemeTextComesThroughThePortWithItsStatedSize();
  TestALightVariantAndAScaleOfOneAreRead();
  TestAReconnectHasNoStart();
  TestAStartOnAReconnectIsAProblem();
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
