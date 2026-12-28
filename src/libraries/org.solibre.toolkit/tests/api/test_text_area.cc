// Covers: text-editor R4, R10, R12, R39
//
// A text area through the public API over a fake platform: its default look
// and role, the setters, and `SetText`, which checks the text once, seals it
// and sends one `set-area-text`, the newest only, never before the last one
// is answered.
#include "solibre/toolkit/text_area.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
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
  Expect(sent.at(0).seen == 0 && sent.at(0).text.bytes == 7);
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

// An `area-edited` for the first node of the window, of the text area.
app::AreaEdited Edited(std::uint32_t serial, std::uint64_t start,
                       std::uint64_t end, std::string text) {
  app::AreaEdited edited;
  edited.window = 1;
  edited.node = 1;
  edited.serial = serial;
  edited.start = start;
  edited.end = end;
  edited.text = std::move(text);
  return edited;
}

std::string Joined(const AreaText &text) {
  return text.Copy(0, text.Size()).value();
}

void TestEachAreaEditFollowsTheCopyAndCallsOnEditedOnce() {
  Harness harness;
  auto &area = ContentOf<TextArea>(harness, harness.App());
  struct Heard {
    std::size_t start;
    std::size_t end;
    std::string inserted;
    std::string text_then;
  };
  std::vector<Heard> heard;
  area.OnEdited([&](std::size_t start, std::size_t end, const AreaText &text) {
    heard.push_back({start, end, Joined(text), Joined(area.Text())});
  });

  Expect(harness.Run({Messages(Edited(1, 0, 0, "hello")),
                      Messages(Edited(2, 1, 3, "ipp"))}) == 1);

  Expect(heard.size() == 2);
  Expect(heard.at(0).start == 0 && heard.at(0).end == 0);
  Expect(heard.at(0).inserted == "hello" && heard.at(0).text_then == "hello");
  Expect(heard.at(1).start == 1 && heard.at(1).end == 3);
  Expect(heard.at(1).inserted == "ipp" && heard.at(1).text_then == "hipplo");
  Expect(Joined(area.Text()) == "hipplo");
}

void TestAnAreaSetMakesTheSetTextTheTextWithNoEditHandlerCalled() {
  Harness harness;
  auto &area = ContentOf<TextArea>(harness, harness.App());
  int edits = 0;
  area.OnEdited(
      [&edits](std::size_t, std::size_t, const AreaText &) { ++edits; });
  const auto set = area.SetText("the set text");
  Expect(set.has_value());

  Expect(harness.Run({Messages(app::AreaSet{1, 1})}) == 1);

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
  Expect(harness.Run({Messages(app::AreaSet{1, 1})}) == 1);

  const TextAreaCaret caret = area.Caret();

  Expect(caret == (TextAreaCaret{1, 1, 0, 3}));
}

// An `area-caret` for the first node of the window.
app::AreaCaret CaretReport(std::uint64_t line, std::uint64_t column,
                           std::uint64_t selected, std::uint64_t lines) {
  app::AreaCaret report;
  report.window = 1;
  report.node = 1;
  report.line = line;
  report.column = column;
  report.selected = selected;
  report.lines = lines;
  return report;
}

// Covers: toolkit-polish R44
void TestACaretReportIsTheCaretAndCallsOnCaretChangedOnlyWhenItDiffers() {
  Harness harness;
  auto &area = ContentOf<TextArea>(harness, harness.App());
  std::vector<TextAreaCaret> heard;
  area.OnCaretChanged(
      [&heard](const TextAreaCaret &caret) { heard.push_back(caret); });

  Expect(harness.Run({Messages(CaretReport(2, 3, 0, 4)),
                      Messages(CaretReport(2, 3, 0, 4)),
                      Messages(CaretReport(2, 4, 1, 4))}) == 1);

  Expect(heard.size() == 2);
  Expect(heard.at(0) == (TextAreaCaret{2, 3, 0, 4}));
  Expect(heard.at(1) == (TextAreaCaret{2, 4, 1, 4}));
  Expect(area.Caret() == (TextAreaCaret{2, 4, 1, 4}));
}

// Covers: file-tracking R33 (a refused set is never held)
void TestARefusedSetCallsOnRefusedAndKeepsTheText() {
  Harness harness;
  std::vector<AreaRefusal> refused;
  auto &area = AreaKeepingRefusals(harness, refused);
  int held = 0;
  area.OnHeld([&held] { ++held; });
  Expect(area.SetText("never held").has_value());

  Expect(harness.Run({Messages(Edited(1, 0, 0, "mine")),
                      Messages(app::AreaRefused{
                          1, 1, app::AreaRefusal::kStale})}) == 1);

  Expect(refused.size() == 1 && refused.at(0) == AreaRefusal::kStale);
  Expect(Joined(area.Text()) == "mine");
  Expect(held == 0);
}

// Covers: file-tracking R33
void TestOnHeldComesAfterTheSetAndBeforeALaterTypedEdit() {
  Harness harness;
  auto &area = ContentOf<TextArea>(harness, harness.App());
  std::vector<std::string> heard;
  area.OnHeld([&] { heard.push_back("held " + Joined(area.Text())); });
  area.OnEdited([&](std::size_t, std::size_t, const AreaText &text) {
    heard.push_back("edited " + Joined(text));
  });
  Expect(area.SetText("reloaded").has_value());

  Expect(harness.Run({Messages(app::AreaSet{1, 1}),
                      Messages(Edited(1, 8, 8, "!"))}) == 1);

  Expect(heard == (std::vector<std::string>{"held reloaded", "edited !"}));
}

// Covers: file-tracking R33
void TestOnHeldWaitsForTheNewestSetWhenOneWaitsBehindTheAnswered() {
  Harness harness;
  auto &area = ContentOf<TextArea>(harness, harness.App());
  std::vector<std::string> heard;
  area.OnHeld([&] { heard.push_back(Joined(area.Text())); });
  SetFirstAndPostSecond(harness, area);

  Expect(harness.Run({Messages(app::AreaSet{1, 1}),
                      Messages(app::AreaSet{1, 1})}) == 1);

  Expect(heard == (std::vector<std::string>{"second"}));
}

// Covers: file-tracking R33
void TestOnRefusedWaitsForTheNewestSetWhenOneWaitsBehindTheRefused() {
  Harness harness;
  std::vector<AreaRefusal> refused;
  auto &area = AreaKeepingRefusals(harness, refused);
  SetFirstAndPostSecond(harness, area);

  Expect(harness.Run(
             {Messages(app::AreaRefused{1, 1, app::AreaRefusal::kStale}),
              Messages(app::AreaRefused{1, 1, app::AreaRefusal::kMemory})}) ==
         1);

  Expect(refused == (std::vector<AreaRefusal>{AreaRefusal::kNoMemory}));
}

void TestAMemoryRefusalIsNoMemory() {
  Harness harness;
  std::vector<AreaRefusal> refused;
  auto &area = AreaKeepingRefusals(harness, refused);
  Expect(area.SetText("too big").has_value());

  Expect(harness.Run({Messages(
             app::AreaRefused{1, 1, app::AreaRefusal::kMemory})}) == 1);

  Expect(refused.size() == 1 && refused.at(0) == AreaRefusal::kNoMemory);
}

void TestTheWaitingSetIsSentWithTheSerialOfTheLastEdit() {
  Harness harness;
  auto &area = ContentOf<TextArea>(harness, harness.App());
  SetFirstAndPostSecond(harness, area);

  Expect(harness.Run({Messages(Edited(7, 0, 0, "typed")),
                      Messages(app::AreaSet{1, 1})}) == 1);

  const auto sent = SentOf<app::SetAreaTextOut>(harness.Platform());
  Expect(sent.size() == 2);
  Expect(sent.at(0).seen == 0 && sent.at(0).text.bytes == 5);
  Expect(sent.at(1).seen == 7 && sent.at(1).text.bytes == 6);
}

void TestAnEditInsertedFromAMemfdIsReadWithoutCopying() {
  Harness harness;
  auto &area = ContentOf<TextArea>(harness, harness.App());
  std::string heard;
  area.OnEdited([&heard](std::size_t, std::size_t, const AreaText &text) {
    heard = Joined(text);
  });
  app::AreaEdited edited = Edited(1, 0, 0, "");
  edited.text_memfd = harness.Platform().text.Provide("a long insertion");

  Expect(harness.Run({Messages(std::move(edited))}) == 1);

  Expect(heard == "a long insertion");
  Expect(Joined(area.Text()) == "a long insertion");
}

void TestAnEditTheToolkitCannotHoldEndsRunWithOutOfMemory() {
  Harness harness;
  (void)ContentOf<TextArea>(harness, harness.App());
  app::AreaEdited edited = Edited(1, 0, 0, "");
  edited.text_memfd = harness.Platform().text.Provide("lost");
  harness.Platform().text.fail_map = true;

  Expect(harness.Run({Messages(std::move(edited))}) == 1);

  Expect(harness.App().LastFailure() == "out of memory");
}

// The worker's hello and session that start a new session.
app::Session NewSession() { return app::Session{1}; }

void TestANewSessionSendsAnEditedAreasCopyAgainAtSerialZero() {
  Harness harness;
  auto &area = ContentOf<TextArea>(harness, harness.App());

  Expect(harness.Run({Messages(Edited(3, 0, 0, "hello")),
                      Messages(app::Hello{app::kMinVersion, app::kMaxVersion},
                               NewSession())}) == 1);

  const auto sent = SentOf<app::SetAreaTextOut>(harness.Platform());
  Expect(sent.size() == 1);
  Expect(sent.at(0).seen == 0 && sent.at(0).text.bytes == 5);
  Expect(harness.Platform().text.sealed.back() == "hello");
  Expect(Joined(area.Text()) == "hello");
}

void TestTheReplayedTextIsAnsweredAndEditsGoOnFromSerialOne() {
  Harness harness;
  auto &area = ContentOf<TextArea>(harness, harness.App());
  std::vector<std::string> inserted;
  area.OnEdited([&inserted](std::size_t, std::size_t, const AreaText &text) {
    inserted.push_back(Joined(text));
  });

  Expect(harness.Run({Messages(Edited(3, 0, 0, "hello")),
                      Messages(app::Hello{app::kMinVersion, app::kMaxVersion},
                               NewSession()),
                      Messages(app::AreaSet{1, 1}),
                      Messages(Edited(1, 5, 5, "!"))}) == 1);

  Expect(Joined(area.Text()) == "hello!");
  Expect(inserted.size() == 2 && inserted.at(1) == "!");
}

void TestASetNotAnsweredBeforeANewSessionIsSentAgain() {
  Harness harness;
  auto &area = ContentOf<TextArea>(harness, harness.App());
  Expect(area.SetText("not answered").has_value());

  Expect(harness.Run({Messages(app::Hello{app::kMinVersion, app::kMaxVersion},
                               NewSession())}) == 1);

  const auto sent = SentOf<app::SetAreaTextOut>(harness.Platform());
  Expect(sent.size() == 2);
  Expect(sent.at(1).seen == 0 && sent.at(1).text.bytes == 12);
}

void TestACopyThatCannotBeSealedAgainEndsRunWithOutOfMemory() {
  Harness harness;
  (void)ContentOf<TextArea>(harness, harness.App());
  harness.Platform().text.fail_seal = true;

  Expect(harness.Run({Messages(Edited(1, 0, 0, "lost")),
                      Messages(app::Hello{app::kMinVersion, app::kMaxVersion},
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
  TestEachAreaEditFollowsTheCopyAndCallsOnEditedOnce();
  TestAnAreaSetMakesTheSetTextTheTextWithNoEditHandlerCalled();
  TestATextTheWorkerTookHasTheCaretAtItsStartWithTheTextsLines();
  TestACaretReportIsTheCaretAndCallsOnCaretChangedOnlyWhenItDiffers();
  TestOnHeldComesAfterTheSetAndBeforeALaterTypedEdit();
  TestOnHeldWaitsForTheNewestSetWhenOneWaitsBehindTheAnswered();
  TestOnRefusedWaitsForTheNewestSetWhenOneWaitsBehindTheRefused();
  TestARefusedSetCallsOnRefusedAndKeepsTheText();
  TestAMemoryRefusalIsNoMemory();
  TestTheWaitingSetIsSentWithTheSerialOfTheLastEdit();
  TestAnEditInsertedFromAMemfdIsReadWithoutCopying();
  TestAnEditTheToolkitCannotHoldEndsRunWithOutOfMemory();
  TestANewSessionSendsAnEditedAreasCopyAgainAtSerialZero();
  TestTheReplayedTextIsAnsweredAndEditsGoOnFromSerialOne();
  TestASetNotAnsweredBeforeANewSessionIsSentAgain();
  TestACopyThatCannotBeSealedAgainEndsRunWithOutOfMemory();
  return check_status();
}
