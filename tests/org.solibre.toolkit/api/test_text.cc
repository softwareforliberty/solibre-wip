// Covers: toolkit-demo R27, R35, R51, R52, R56, R57
//
// The label, the button and the text field through the public API: each one's
// default look, role and label, each setter, the click that reaches
// `OnClicked`, the edit that `OnEdited` amends with the edit's serial, and
// every refusal giving its error with nothing sent.
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "../../support/check.h"
#include "../../support/cxx/expect.h"
#include "../fake_platform.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/button.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/text_field.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/window.h"

// The numbers are ids, serials and the interface's ranges, and each test names
// the type of the widget it makes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Box;
using solibre::toolkit::Button;
using solibre::toolkit::Error;
using solibre::toolkit::Label;
using solibre::toolkit::Overflow;
using solibre::toolkit::TextAlign;
using solibre::toolkit::TextField;
using solibre::toolkit::Wrap;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;

bool Is(const auto &result, Error error) {
  return !result.has_value() && result.error() == error;
}

// A widget as the window's content, node 1.
template <typename W, typename... Args>
W &ContentOf(Harness &harness, Args &&...args) {
  auto content = harness.MakeWindow().SetContent(
      std::make_unique<W>(std::forward<Args>(args)...));
  Expect(content.has_value());
  return content->get();
}

void TestALabelHasTheBodyLookTheLabelRoleAndItsTextAsItsLabel() {
  Harness harness;
  (void)ContentOf<Label>(harness, std::string("Toolkit demo"));

  Expect(harness.Run() == 1);

  const auto set = LastFor<app::SetText>(harness.Platform(), 1);
  Expect(set.text == "Toolkit demo");
  Expect(set.font == "font.body" && set.colour == "text.body");
  Expect(set.item.role == "label" && set.item.label == "Toolkit demo");
  Expect(set.align == app::TextAlign::kStart);
  Expect(set.wrap == app::TextWrap::kNone && set.max_lines == 0);
  Expect(set.overflow == app::Overflow::kClip);
}

void TestALabelsSettersSendTheValuesOfTheInterface() {
  Harness harness;
  Label &label = ContentOf<Label>(harness, std::string("a"));
  Expect(label.SetText("b").has_value());
  Expect(label.Text() == "b");
  Expect(label.SetFont("font.title").has_value());
  Expect(label.SetColour("text.secondary").has_value());
  Expect(label.SetAlign(TextAlign::kCentre).has_value());
  Expect(label.SetWrap(Wrap::kWords).has_value());
  Expect(label.SetMaxLines(1).has_value());
  Expect(label.SetOverflow(Overflow::kEllipsis).has_value());

  Expect(harness.Run() == 1);

  const auto set = LastFor<app::SetText>(harness.Platform(), 1);
  Expect(set.text == "b" && set.item.label == "b");
  Expect(set.font == "font.title" && set.colour == "text.secondary");
  Expect(set.align == app::TextAlign::kCentre);
  Expect(set.wrap == app::TextWrap::kWords && set.max_lines == 1);
  Expect(set.overflow == app::Overflow::kEllipsis);
}

void TestALabelStaysWhatTheAppSetItToAfterTheTextChanges() {
  Harness harness;
  Label &label = ContentOf<Label>(harness, std::string("a"));
  Expect(label.SetLabel("Greeting").has_value());
  Expect(label.SetText("hello").has_value());

  Expect(harness.Run() == 1);

  const auto set = LastFor<app::SetText>(harness.Platform(), 1);
  Expect(set.text == "hello" && set.item.label == "Greeting");
}

void TestALongTextIsRefusedAndALongLabelIsCutAtACodePoint() {
  Harness harness;
  Label &label = ContentOf<Label>(harness, std::string("a"));

  Expect(Is(label.SetText(std::string(4097, 'a')), Error::kTextTooLong));
  Expect(Is(label.SetFont(std::string(65, 'f')), Error::kOutOfRange));
  Expect(Is(label.SetColour(std::string(65, 'c')), Error::kOutOfRange));
  Expect(Is(label.SetMaxLines(1001), Error::kOutOfRange));
  Expect(label.SetText(std::string(300, 'b')).has_value());

  Expect(harness.Run() == 1);
  const auto set = LastFor<app::SetText>(harness.Platform(), 1);
  Expect(set.text.size() == 300);
  Expect(set.item.label.size() == 256);
  Expect(set.font == "font.body");
}

void TestALabelWithAnOverlongTextIsRefusedWhenItJoinsAWindow() {
  Harness harness;
  Box &box = ContentOf<Box>(harness);

  Expect(Is(box.Add(std::make_unique<Label>(std::string(4097, 'a'))),
            Error::kTextTooLong));
  Expect(harness.Run() == 1);
  Expect(harness.Platform().Count<app::SetText>() == 0);
}

void TestAButtonIsAButtonWithItsTextInsideCentred() {
  Harness harness;
  (void)ContentOf<Button>(harness, std::string("Count"));

  Expect(harness.Run() == 1);

  const auto button = LastFor<app::SetButton>(harness.Platform(), 1);
  Expect(button.item.role == "button" && button.item.label == "Count");
  Expect(button.container.fill == "button.fill");
  Expect(button.container.radius == "button.radius");
  Expect(button.container.padding_top == "8" &&
         button.container.padding_bottom == "8");
  Expect(button.container.padding_left == "16" &&
         button.container.padding_right == "16");
  Expect(button.direction == app::Direction::kRow);
  Expect(button.justify == app::Justify::kCentre);
  Expect(button.align == app::Align::kCentre);
  Expect(button.enabled);
  const auto text = LastFor<app::SetText>(harness.Platform(), 2);
  Expect(text.text == "Count");
  Expect(text.font == "font.body" && text.colour == "button.text");
  Expect(text.align == app::TextAlign::kCentre);
  const auto adds = SentOf<app::NodeAdd>(harness.Platform());
  Expect(adds.size() == 2);
  Expect(adds.at(1).parent == 1 && adds.at(1).kind == app::NodeKind::kText);
}

void TestAButtonsTextAndEnabledStateCanChange() {
  Harness harness;
  Button &button = ContentOf<Button>(harness, std::string("Count"));
  Expect(button.SetText("Clicked").has_value());
  Expect(button.SetEnabled(false).has_value());
  Expect(Is(button.SetText(std::string(4097, 'a')), Error::kTextTooLong));

  Expect(harness.Run() == 1);

  const auto set = LastFor<app::SetButton>(harness.Platform(), 1);
  Expect(!set.enabled);
  Expect(set.item.label == "Clicked");
  Expect(LastFor<app::SetText>(harness.Platform(), 2).text == "Clicked");
}

void TestAClickOnAButtonRunsItsHandlerOnce() {
  Harness harness;
  Button &button = ContentOf<Button>(harness, std::string("Count"));
  int clicks = 0;
  button.OnClicked([&clicks] { ++clicks; });

  const int status =
      harness.Run({Messages({app::Region{1, 1, app::RegionKind::kPressed}}),
                   Messages({app::Region{1, 1, app::RegionKind::kReleased}}),
                   Messages({app::Region{1, 1, app::RegionKind::kClicked}})});

  Expect(status == 1);
  Expect(clicks == 1);
}

void TestAHandlerThatChangesAWidgetSendsItInTheSameTransaction() {
  Harness harness;
  Button &button = ContentOf<Button>(harness, std::string("Count"));
  button.OnClicked(
      [&button] { Expect(button.SetText("Clicked").has_value()); });

  Expect(harness.Run(
             {Messages({app::Region{1, 1, app::RegionKind::kClicked}})}) == 1);

  const auto texts = SentOf<app::SetText>(harness.Platform());
  Expect(texts.size() == 2);
  Expect(texts.at(1).text == "Clicked");
  // The replay's commit and the click's.
  Expect(harness.Platform().Count<app::Commit>() == 2);
}

void TestAFieldHasTheFieldLookTheRoleAndItsPlaceholderAsItsLabel() {
  Harness harness;
  TextField &field = ContentOf<TextField>(harness);
  Expect(field.SetPlaceholder("Type something").has_value());

  Expect(harness.Run() == 1);

  const auto set = LastFor<app::SetField>(harness.Platform(), 1);
  Expect(set.item.role == "text-field");
  Expect(set.item.label == "Type something");
  Expect(set.placeholder == "Type something");
  Expect(set.item.height == 36);
  Expect(set.container.fill == "field.fill");
  Expect(set.container.border == "field.border" &&
         set.container.border_width == 1);
  Expect(set.container.radius == "field.radius");
  Expect(set.container.padding_top == "8" && set.container.padding_left == "8");
  Expect(set.font == "font.body" && set.colour == "text.body");
  Expect(set.enabled && set.max_length == 1024 && set.seen == 0);
}

void TestAFieldsSettersSendTheValuesOfTheInterface() {
  Harness harness;
  TextField &field = ContentOf<TextField>(harness);
  Expect(field.SetText("hello").has_value());
  Expect(field.Text() == "hello");
  Expect(field.SetMaxLength(10).has_value());
  Expect(field.SetEnabled(false).has_value());

  Expect(harness.Run() == 1);

  const auto set = LastFor<app::SetField>(harness.Platform(), 1);
  Expect(set.text == "hello" && set.max_length == 10 && !set.enabled);
}

void TestATextPastTheMaximumLengthAndAMaximumBelowTheTextAreRefused() {
  Harness harness;
  TextField &field = ContentOf<TextField>(harness);
  Expect(field.SetMaxLength(5).has_value());
  Expect(field.SetText("12345").has_value());

  Expect(Is(field.SetText("123456"), Error::kFieldTextTooLong));
  Expect(Is(field.SetMaxLength(4), Error::kFieldTextTooLong));
  Expect(Is(field.SetMaxLength(0), Error::kOutOfRange));
  Expect(Is(field.SetMaxLength(1025), Error::kOutOfRange));
  Expect(Is(field.SetPlaceholder(std::string(257, 'a')), Error::kTextTooLong));

  Expect(field.Text() == "12345");
  Expect(harness.Run() == 1);
  const auto set = LastFor<app::SetField>(harness.Platform(), 1);
  Expect(set.text == "12345" && set.max_length == 5);
}

void TestAnEditIsKeptAndItsAmendmentIsSentWithTheEditsSerial() {
  Harness harness;
  TextField &field = ContentOf<TextField>(harness);
  std::vector<std::string> edits;
  field.OnEdited(
      [&edits](const std::string &text) -> std::optional<std::string> {
        edits.push_back(text);
        std::string digits;
        for (const char c : text) {
          if (c >= '0' && c <= '9') {
            digits += c;
          }
        }
        return digits;
      });

  Expect(harness.Run({Messages({app::Edited{1, 1, 7, "12ab"}})}) == 1);

  Expect(edits == std::vector<std::string>{"12ab"});
  Expect(field.Text() == "12");
  const auto sets = SentOf<app::SetField>(harness.Platform());
  Expect(sets.size() == 2);
  Expect(sets.at(1).text == "12" && sets.at(1).seen == 7);
}

void TestAnEditThatTheAppLeavesAloneSendsNothingBack() {
  Harness harness;
  TextField &field = ContentOf<TextField>(harness);
  field.OnEdited([](const std::string &) { return std::nullopt; });

  Expect(harness.Run({Messages({app::Edited{1, 1, 3, "abc"}})}) == 1);

  Expect(field.Text() == "abc");
  Expect(SentOf<app::SetField>(harness.Platform()).size() == 1);
  Expect(harness.Platform().Count<app::Commit>() == 1);
}

void TestAnEditWithNoHandlerIsKeptAndEnterReachesItsHandler() {
  Harness harness;
  const TextField &field = ContentOf<TextField>(harness);
  int submits = 0;

  Expect(harness.Run({Messages({app::Edited{1, 1, 1, "xyz"}})}) == 1);
  Expect(field.Text() == "xyz");

  Harness second;
  TextField &other = ContentOf<TextField>(second);
  other.OnSubmitted([&submits] { ++submits; });
  Expect(second.Run({Messages({app::Submitted{1, 1}})}) == 1);
  Expect(submits == 1);
}

void TestAnAmendmentThatBreaksARuleIsDroppedAndTheEditStands() {
  Harness harness;
  TextField &field = ContentOf<TextField>(harness);
  Expect(field.SetMaxLength(3).has_value());
  field.OnEdited([](const std::string &) {
    return std::optional<std::string>("way too long");
  });

  Expect(harness.Run({Messages({app::Edited{1, 1, 2, "abc"}})}) == 1);

  Expect(field.Text() == "abc");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)

int main() {
  TestALabelHasTheBodyLookTheLabelRoleAndItsTextAsItsLabel();
  TestALabelsSettersSendTheValuesOfTheInterface();
  TestALabelStaysWhatTheAppSetItToAfterTheTextChanges();
  TestALongTextIsRefusedAndALongLabelIsCutAtACodePoint();
  TestALabelWithAnOverlongTextIsRefusedWhenItJoinsAWindow();
  TestAButtonIsAButtonWithItsTextInsideCentred();
  TestAButtonsTextAndEnabledStateCanChange();
  TestAClickOnAButtonRunsItsHandlerOnce();
  TestAHandlerThatChangesAWidgetSendsItInTheSameTransaction();
  TestAFieldHasTheFieldLookTheRoleAndItsPlaceholderAsItsLabel();
  TestAFieldsSettersSendTheValuesOfTheInterface();
  TestATextPastTheMaximumLengthAndAMaximumBelowTheTextAreRefused();
  TestAnEditIsKeptAndItsAmendmentIsSentWithTheEditsSerial();
  TestAnEditThatTheAppLeavesAloneSendsNothingBack();
  TestAnEditWithNoHandlerIsKeptAndEnterReachesItsHandler();
  TestAnAmendmentThatBreaksARuleIsDroppedAndTheEditStands();
  return check_status();
}
