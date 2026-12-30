// Covers: text-editor R4, R10, R12, R39
//
// A text area through the public API over a fake platform: its default look
// and role, the setters, and `SetText`, which checks the text once, seals it
// and sends one `set-area-text`, the newest only, never before the last one
// is answered.
#include "solibre/toolkit/text_area.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/area_text.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/types.h"

// The sizes and bytes below are test data.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Application;
using solibre::toolkit::AreaRefusal;
using solibre::toolkit::AreaText;
using solibre::toolkit::Error;
using solibre::toolkit::Metric;
using solibre::toolkit::TextArea;
using solibre::toolkit::TextAreaCaret;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;

void TestATextAreaStartsWithTheDefaultLookAndRole() {
  Harness harness;
  (void)ContentOf<TextArea>(harness, harness.App());

  Expect(harness.Run() == 1);

  const auto adds = SentOf<app::NodeAdd>(harness.Platform());
  Expect(adds.size() == 1 && adds.at(0).kind == app::NodeKind::kTextArea);
  const auto sets = SentOf<app::SetTextArea>(harness.Platform());
  Expect(sets.size() == 1);
  const app::SetTextArea &set = sets.at(0);
  Expect(set.item.role == "text-area" && set.item.label.empty());
  Expect(set.container.fill == "text-area.fill");
  Expect(set.container.padding_top == "8" &&
         set.container.padding_right == "8");
  Expect(set.container.padding_bottom == "8" &&
         set.container.padding_left == "8");
  Expect(set.container.border.empty() && set.container.border_width == 0);
  Expect(set.font == "font.mono" && set.colour == "text.body");
  Expect(set.item.enabled);
}

void TestTheSettersChangeTheLook() {
  Harness harness;
  auto &area = ContentOf<TextArea>(harness, harness.App());

  Expect(area.SetFont("font.body").has_value());
  Expect(area.SetColour("#102030").has_value());
  Expect(area.SetEnabled(false).has_value());
  Expect(area.SetPadding(Metric::Units(12)).has_value());
  Expect(harness.Run() == 1);

  const app::SetTextArea set =
      SentOf<app::SetTextArea>(harness.Platform()).at(0);
  Expect(set.font == "font.body" && set.colour == "#102030" &&
         !set.item.enabled);
  Expect(set.container.padding_top == "12" &&
         set.container.padding_left == "12");
}

void TestASetterThatBreaksARuleChangesNothing() {
  Harness harness;
  auto &area = ContentOf<TextArea>(harness, harness.App());

  Expect(Is(area.SetFont(std::string(65, 'f')), Error::kOutOfRange));
  Expect(Is(area.SetPadding(Metric::Units(5000)), Error::kOutOfRange));
  Expect(harness.Run() == 1);

  const app::SetTextArea set =
      SentOf<app::SetTextArea>(harness.Platform()).at(0);
  Expect(set.font == "font.mono" && set.container.padding_top == "8");
}

void TestATextAreaStartsEmpty() {
  Harness harness;
  const TextArea area(harness.App());

  Expect(area.Text().Size() == 0);
}

void TestSetTextSendsOneSetWithTheSerialZeroAndSealedMemory() {
  Harness harness;
  auto &area = ContentOf<TextArea>(harness, harness.App());

  const auto set = area.SetText("one\ntwo");
  Expect(set.has_value() && set->Size() == 7);
  Expect(harness.Run() == 1);

  const auto sent = SentOf<app::SetAreaTextOut>(harness.Platform());
  Expect(sent.size() == 1);
  Expect(sent.at(0).text.bytes == 7);
  Expect(harness.Platform().text.sealed.size() == 1);
  Expect(harness.Platform().text.sealed.at(0) == "one\ntwo");
  Expect(harness.Platform().SentWithPixels() == 1);
  // The copy stays as it was until the worker answers.
  Expect(area.Text().Size() == 0);
}

void TestAnEmptyTextIsSentWithNoMemory() {
  Harness harness;
  auto &area = ContentOf<TextArea>(harness, harness.App());

  Expect(area.SetText("").has_value());
  Expect(harness.Run() == 1);

  Expect(SentOf<app::SetAreaTextOut>(harness.Platform()).size() == 1);
  Expect(harness.Platform().SentWithPixels() == 0);
}

void TestATextThatIsNotTextIsRefusedAndNothingIsSent() {
  Harness harness;
  auto &area = ContentOf<TextArea>(harness, harness.App());

  Expect(Is(area.SetText("bad \xff byte"), Error::kTextInvalid));
  Expect(Is(area.SetText(std::string_view("nul\0", 4)), Error::kTextInvalid));
  Expect(harness.Run() == 1);

  Expect(SentOf<app::SetAreaTextOut>(harness.Platform()).empty());
  Expect(harness.Platform().text.sealed.empty());
}

void TestATextTheToolkitCannotSealIsNoMemory() {
  Harness harness;
  auto &area = ContentOf<TextArea>(harness, harness.App());
  harness.Platform().text.fail_seal = true;

  Expect(Is(area.SetText("text"), Error::kNoMemory));
  Expect(harness.Run() == 1);

  Expect(SentOf<app::SetAreaTextOut>(harness.Platform()).empty());
}

void TestSetTextBeforeTheApplicationIsConnectedIsNotConnected() {
  Application application;
  TextArea area(application);

  Expect(Is(area.SetText("text"), Error::kNotConnected));
}

void TestOnlyTheNewestSetOfATurnIsSent() {
  Harness harness;
  auto &area = ContentOf<TextArea>(harness, harness.App());

  Expect(area.SetText("first").has_value());
  Expect(area.SetText("the newest").has_value());
  Expect(harness.Run() == 1);

  const auto sent = SentOf<app::SetAreaTextOut>(harness.Platform());
  Expect(sent.size() == 1 && sent.at(0).text.bytes == 10);
}

// The text area of the harness's window, which keeps the refusals it is told
// of in `refused`.
TextArea &AreaKeepingRefusals(Harness &harness,
                              std::vector<AreaRefusal> &refused) {
  auto &area = ContentOf<TextArea>(harness, harness.App());
  area.OnRefused([&refused](AreaRefusal reason) { refused.push_back(reason); });
  return area;
}

// Sets `first` at once, and posts a set of `second` that has to wait while the
// first is not answered.
void SetFirstAndPostSecond(Harness &harness, TextArea &area) {
  Expect(area.SetText("first").has_value());
  harness.App().Post([&area] { Expect(area.SetText("second").has_value()); });
}

void TestASetWaitsWhileAnEarlierOneIsNotAnswered() {
  Harness harness;
  auto &area = ContentOf<TextArea>(harness, harness.App());
  SetFirstAndPostSecond(harness, area);

  Expect(harness.Run() == 1);

  Expect(SentOf<app::SetAreaTextOut>(harness.Platform()).size() == 1);
}

std::string Joined(const AreaText &text) {
  return text.Copy(0, text.Size()).value();
}

void TestAnAreaSetMakesTheSetTextTheTextWithNoEditHandlerCalled() {
  Harness harness;
  auto &area = ContentOf<TextArea>(harness, harness.App());
  int edits = 0;
  area.OnEdited(
      [&edits](std::size_t, std::size_t, const AreaText &) { ++edits; });
  const auto set = area.SetText("the set text");
  Expect(set.has_value());

  Expect(harness.Run({Messages(app::AreaSet{.window = 1, .node = 1})}) == 1);

  Expect(area.Text() == *set);
  Expect(Joined(area.Text()) == "the set text");
  Expect(edits == 0);
}

// Covers: toolkit-polish R44
void TestATextTheWorkerTookHasTheCaretAtItsStartWithTheTextsLines() {
  Harness harness;
  auto &area = ContentOf<TextArea>(harness, harness.App());
  Expect(area.Caret() == TextAreaCaret{});
  Expect(area.SetText("one\ntwo\r\nthree").has_value());
  Expect(harness.Run({Messages(app::AreaSet{.window = 1, .node = 1})}) == 1);

  const TextAreaCaret caret = area.Caret();

  Expect(caret ==
         (TextAreaCaret{.line = 1, .column = 1, .selected = 0, .lines = 3}));
}

// Covers: file-tracking R33 (a refused set is never held)
void TestARefusedSetCallsOnRefusedAndKeepsTheText() {
  Harness harness;
  std::vector<AreaRefusal> refused;
  auto &area = AreaKeepingRefusals(harness, refused);
  int held = 0;
  area.OnHeld([&held] { ++held; });
  Expect(area.SetText("never held").has_value());

  Expect(harness.Run({Messages(app::AreaRefused{
             .window = 1, .node = 1, .reason = app::AreaRefusal::kMemory})}) ==
         1);

  Expect(refused.size() == 1 && refused.at(0) == AreaRefusal::kNoMemory);
  Expect(Joined(area.Text()).empty());
  Expect(held == 0);
}

// Covers: file-tracking R33
void TestOnHeldComesAfterTheSetWithTheSetTextHeld() {
  Harness harness;
  auto &area = ContentOf<TextArea>(harness, harness.App());
  std::vector<std::string> heard;
  area.OnHeld([&] { heard.push_back("held " + Joined(area.Text())); });
  Expect(area.SetText("reloaded").has_value());

  Expect(harness.Run({Messages(app::AreaSet{.window = 1, .node = 1})}) == 1);

  Expect(heard == (std::vector<std::string>{"held reloaded"}));
}

// Covers: file-tracking R33
void TestOnHeldWaitsForTheNewestSetWhenOneWaitsBehindTheAnswered() {
  Harness harness;
  auto &area = ContentOf<TextArea>(harness, harness.App());
  std::vector<std::string> heard;
  area.OnHeld([&] { heard.push_back(Joined(area.Text())); });
  SetFirstAndPostSecond(harness, area);

  Expect(harness.Run({Messages(app::AreaSet{.window = 1, .node = 1}),
                      Messages(app::AreaSet{.window = 1, .node = 1})}) == 1);

  Expect(heard == (std::vector<std::string>{"second"}));
}

// Covers: file-tracking R33
void TestOnRefusedWaitsForTheNewestSetWhenOneWaitsBehindTheRefused() {
  Harness harness;
  std::vector<AreaRefusal> refused;
  auto &area = AreaKeepingRefusals(harness, refused);
  SetFirstAndPostSecond(harness, area);

  Expect(harness.Run(
             {Messages(app::AreaRefused{
                  .window = 1, .node = 1, .reason = app::AreaRefusal::kMemory}),
              Messages(app::AreaRefused{
                  .window = 1,
                  .node = 1,
                  .reason = app::AreaRefusal::kMemory})}) == 1);

  Expect(refused == (std::vector<AreaRefusal>{AreaRefusal::kNoMemory}));
}

// The worker's hello and session that start a new session.
app::Session NewSession() { return app::Session{1}; }

// jscpd:ignore-start (each case sets a text, has it answered and starts a
// session)
void TestANewSessionSendsTheAnsweredCopyAgainAtSerialZero() {
  Harness harness;
  auto &area = ContentOf<TextArea>(harness, harness.App());
  Expect(area.SetText("hello").has_value());

  Expect(harness.Run({Messages(app::AreaSet{.window = 1, .node = 1}),
                      Messages(app::Hello{.min_version = app::kMinVersion,
                                          .max_version = app::kMaxVersion},
                               NewSession())}) == 1);

  const auto sent = SentOf<app::SetAreaTextOut>(harness.Platform());
  Expect(sent.size() == 2);
  Expect(sent.at(1).text.bytes == 5 && sent.at(1).serial == 0);
  Expect(harness.Platform().text.sealed.back() == "hello");
  Expect(Joined(area.Text()) == "hello");
}

void TestTheReplayedTextIsAnswered() {
  Harness harness;
  auto &area = ContentOf<TextArea>(harness, harness.App());
  Expect(area.SetText("hello").has_value());

  Expect(harness.Run({Messages(app::AreaSet{.window = 1, .node = 1}),
                      Messages(app::Hello{.min_version = app::kMinVersion,
                                          .max_version = app::kMaxVersion},
                               NewSession()),
                      Messages(app::AreaSet{.window = 1, .node = 1})}) == 1);

  Expect(Joined(area.Text()) == "hello");
}

void TestASetNotAnsweredBeforeANewSessionIsSentAgain() {
  Harness harness;
  auto &area = ContentOf<TextArea>(harness, harness.App());
  Expect(area.SetText("not answered").has_value());

  Expect(harness.Run({Messages(app::Hello{.min_version = app::kMinVersion,
                                          .max_version = app::kMaxVersion},
                               NewSession())}) == 1);

  const auto sent = SentOf<app::SetAreaTextOut>(harness.Platform());
  Expect(sent.size() == 2);
  Expect(sent.at(1).text.bytes == 12);
}
// jscpd:ignore-end

void TestACopyThatCannotBeSealedAgainEndsRunWithOutOfMemory() {
  Harness harness;
  auto &area = ContentOf<TextArea>(harness, harness.App());
  Expect(area.SetText("lost").has_value());
  harness.Platform().text.fail_seal = true;

  Expect(harness.Run({Messages(app::AreaSet{.window = 1, .node = 1}),
                      Messages(app::Hello{.min_version = app::kMinVersion,
                                          .max_version = app::kMaxVersion},
                               NewSession())}) == 1);

  Expect(harness.App().LastFailure() == "out of memory");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestATextAreaStartsWithTheDefaultLookAndRole();
  TestTheSettersChangeTheLook();
  TestASetterThatBreaksARuleChangesNothing();
  TestATextAreaStartsEmpty();
  TestSetTextSendsOneSetWithTheSerialZeroAndSealedMemory();
  TestAnEmptyTextIsSentWithNoMemory();
  TestATextThatIsNotTextIsRefusedAndNothingIsSent();
  TestATextTheToolkitCannotSealIsNoMemory();
  TestSetTextBeforeTheApplicationIsConnectedIsNotConnected();
  TestOnlyTheNewestSetOfATurnIsSent();
  TestASetWaitsWhileAnEarlierOneIsNotAnswered();
  TestAnAreaSetMakesTheSetTextTheTextWithNoEditHandlerCalled();
  TestATextTheWorkerTookHasTheCaretAtItsStartWithTheTextsLines();
  TestOnHeldComesAfterTheSetWithTheSetTextHeld();
  TestOnHeldWaitsForTheNewestSetWhenOneWaitsBehindTheAnswered();
  TestOnRefusedWaitsForTheNewestSetWhenOneWaitsBehindTheRefused();
  TestARefusedSetCallsOnRefusedAndKeepsTheText();
  TestANewSessionSendsTheAnsweredCopyAgainAtSerialZero();
  TestTheReplayedTextIsAnswered();
  TestASetNotAnsweredBeforeANewSessionIsSentAgain();
  TestACopyThatCannotBeSealedAgainEndsRunWithOutOfMemory();
  return check_status();
}
