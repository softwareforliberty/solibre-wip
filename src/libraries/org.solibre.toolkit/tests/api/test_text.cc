// Covers: toolkit-demo R27, R35, R51, R52, R56, R57, desktop R26, R67;
// files-app R37, R42, R43, R44; canvas-slider R11, R19
//
// The label, the button and the text field through the public API: each one's
// default look, role and label, each setter, the click that reaches
// `OnClicked`, the edit that `OnEdited` amends with the edit's serial, and
// every refusal giving its error with nothing sent.
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"
#include "core/events.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/widget_node.h"
#include "core/window_model.h"
#include "edit_field.h"
#include "harness.h"
#include "in_turns.h"
#include "protocol/app.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/button.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/modifiers.h"
#include "solibre/toolkit/switch.h"
#include "solibre/toolkit/text_field.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/widget.h"
#include "solibre/toolkit/window.h"

// The numbers are ids, serials and the interface's ranges, and each test names
// the type of the widget it makes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Box;
using solibre::toolkit::Button;
using solibre::toolkit::Click;
using solibre::toolkit::Error;
using solibre::toolkit::Label;
using solibre::toolkit::Metric;
using solibre::toolkit::Modifier;
using solibre::toolkit::Overflow;
using solibre::toolkit::Switch;
using solibre::toolkit::TextAlign;
using solibre::toolkit::TextField;
using solibre::toolkit::Widget;
using solibre::toolkit::Window;
using solibre::toolkit::Wrap;
using solibre::toolkit::detail::Axis;
using solibre::toolkit::detail::BoxLook;
using solibre::toolkit::detail::Kind;
using solibre::toolkit::detail::NodeState;
using solibre::toolkit::detail::PointerInput;
using solibre::toolkit::detail::Properties;
using solibre::toolkit::detail::WidgetNode;
using solibre::toolkit::detail::WindowModel;
using solibre::toolkit::testing::EditField;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::SubmitField;
// jscpd:ignore-start (each file names the harness symbols it uses)
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

// A `region` of the button that is window 1's content, of `kind`, and of the
// `count`th click.
app::Region ButtonRegion(app::RegionKind kind, std::uint8_t count = 0) {
  return app::Region{.window = 1, .region = 1, .kind = kind, .count = count};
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

// Covers: toolkit-polish R15, R18: a label linked to a switch names its track,
// the node that takes input; a label cannot be linked to a label.
void TestALabelLinkedToASwitchNamesItsTrack() {
  Harness harness;
  Box &box = ContentOf<Box>(harness);
  Label &label =
      box.Add(std::make_unique<Label>(std::string("Appearance"))).value();
  Switch &flipper =
      box.Add(std::make_unique<Switch>(std::string("Dark"))).value();
  Label &other = box.Add(std::make_unique<Label>(std::string("x"))).value();
  Expect(label.SetFor(flipper).has_value());
  Expect(Is(label.SetFor(other), Error::kOutOfRange));
  Expect(Is(label.SetFor(label), Error::kOutOfRange));

  Expect(harness.Run() == 1);

  const auto tracks = SentOf<app::SetSwitch>(harness.Platform());
  Expect(tracks.size() == 1);
  Expect(tracks.at(0).item.label == "Appearance");
  const auto text = LastFor<app::SetText>(harness.Platform(), 2);
  Expect(text.label_for == 5);

  label.ClearFor();
  Expect(harness.Run() == 1);
  Expect(LastFor<app::SetText>(harness.Platform(), 2).label_for == -1);
  Expect(LastFor<app::SetSwitch>(harness.Platform(), 5).item.label == "Dark");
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
  Expect(button.item.enabled);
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
  Expect(!set.item.enabled);
  Expect(set.item.label == "Clicked");
  Expect(LastFor<app::SetText>(harness.Platform(), 2).text == "Clicked");
}

void TestAClickOnAButtonRunsItsHandlerOnce() {
  Harness harness;
  Button &button = ContentOf<Button>(harness, std::string("Count"));
  int clicks = 0;
  button.OnClicked([&clicks] { ++clicks; });

  const int status =
      harness.Run({Messages(ButtonRegion(app::RegionKind::kPressed)),
                   Messages(ButtonRegion(app::RegionKind::kReleased)),
                   Messages(ButtonRegion(app::RegionKind::kClicked, 1))});

  Expect(status == 1);
  Expect(clicks == 1);
}

// Covers: desktop R73: a handler that takes the count is given each click's.
void TestAClickHandlerThatTakesTheCountIsGivenIt() {
  Harness harness;
  Button &button = ContentOf<Button>(harness, std::string("Count"));
  std::vector<std::uint32_t> counts;
  button.OnClicked([&counts](Click click) { counts.push_back(click.count); });

  Expect(harness.Run({Messages(ButtonRegion(app::RegionKind::kPressed)),
                      Messages(ButtonRegion(app::RegionKind::kClicked, 1)),
                      Messages(ButtonRegion(app::RegionKind::kClicked, 2))}) ==
         1);

  Expect(counts == (std::vector<std::uint32_t>{1, 2}));
}

// Covers: toolkit-parts R4: the handler is given the modifiers of the click,
// and the handler set last, of either form, is the one that runs.
void TestAClickHandlerIsGivenTheModifiersAndTheLastHandlerRuns() {
  Harness harness;
  Button &button = ContentOf<Button>(harness, std::string("Open"));
  std::vector<Click> clicks;
  int plain = 0;
  button.OnClicked([&clicks](Click click) { clicks.push_back(click); });
  button.OnClicked([&plain] { ++plain; });
  button.OnClicked([&clicks](Click click) { clicks.push_back(click); });

  constexpr std::uint8_t kAlt = 4;
  Expect(harness.Run({Messages(app::Region{.window = 1,
                                           .region = 1,
                                           .kind = app::RegionKind::kClicked,
                                           .count = 1,
                                           .modifiers = kAlt})}) == 1);

  Expect(plain == 0);
  Expect(clicks.size() == 1);
  Expect(clicks.front().count == 1);
  Expect(clicks.front().modifiers.Has(Modifier::kAlt));
  Expect(!clicks.front().modifiers.Has(Modifier::kCtrl));
}

void TestAHandlerThatChangesAWidgetSendsItInTheSameTransaction() {
  Harness harness;
  Button &button = ContentOf<Button>(harness, std::string("Count"));
  button.OnClicked(
      [&button] { Expect(button.SetText("Clicked").has_value()); });

  Expect(harness.Run({Messages(ButtonRegion(app::RegionKind::kClicked, 1))}) ==
         1);

  const auto texts = SentOf<app::SetText>(harness.Platform());
  Expect(texts.size() == 2);
  Expect(texts.at(1).text == "Clicked");
  // The replay's commit and the click's.
  Expect(harness.Platform().Count<app::Commit>() == 2);
}

// Covers: desktop R26: a button that asked to hear the pointer sends
// `hover-events`, is given each `hovered`, and asks no more when its handler
// is cleared.
void TestAButtonHearsThePointerComeAndGoOnlyWhileItAsks() {
  Harness harness;
  Button &button = ContentOf<Button>(harness, std::string("Menu"));
  std::vector<bool> hovers;
  Expect(button.OnHovered([&hovers](bool inside) { hovers.push_back(inside); })
             .has_value());

  Expect(harness.Run(
             {Messages(app::Hovered{.window = 1, .node = 1, .inside = true}),
              Messages(app::Hovered{.window = 1, .node = 1, .inside = false}),
              Messages(
                  app::Hovered{.window = 1, .node = 7, .inside = true})}) == 1);

  Expect(hovers == (std::vector<bool>{true, false}));
  Expect(LastFor<app::SetButton>(harness.Platform(), 1).hover_events);

  Harness quiet;
  Button &other = ContentOf<Button>(quiet, std::string("Menu"));
  int heard = 0;
  Expect(other.OnHovered([&heard](bool) { ++heard; }).has_value());
  Expect(other.OnHovered({}).has_value());
  Expect(quiet.Run({Messages(
             app::Hovered{.window = 1, .node = 1, .inside = true})}) == 1);
  Expect(heard == 0);
  Expect(!LastFor<app::SetButton>(quiet.Platform(), 1).hover_events);
}

// Covers: desktop R68: a button's fill, radius and padding are sent as the
// container's, and each refusal gives its error and changes nothing.
void TestAButtonsFillRadiusAndPaddingAreSent() {
  Harness harness;
  Button &button = ContentOf<Button>(harness, std::string("Tile"));
  Expect(button.SetFill("tile.fill").has_value());
  Expect(button.SetRadius(Metric::Units(6)).has_value());
  Expect(button
             .SetPadding(Metric::Units(1), Metric::Units(2),
                         Metric::Role("tile.pad"), Metric::Units(4))
             .has_value());
  Expect(Is(button.SetRadius(Metric::Units(1001)), Error::kOutOfRange));
  Expect(Is(button.SetPadding(Metric::Units(-1), Metric::Units(0),
                              Metric::Units(0), Metric::Units(0)),
            Error::kOutOfRange));

  Expect(harness.Run() == 1);

  const auto set = LastFor<app::SetButton>(harness.Platform(), 1);
  Expect(set.container.fill == "tile.fill");
  Expect(set.container.radius == "6");
  Expect(set.container.padding_top == "1" &&
         set.container.padding_right == "2");
  Expect(set.container.padding_bottom == "tile.pad" &&
         set.container.padding_left == "4");
}

// Covers: desktop R68: content replaces the button's text, `SetText` puts
// the text back, and each swap is one remove and one add.
void TestAButtonsContentReplacesItsTextAndSetTextReplacesTheContent() {
  Harness harness;
  Button &button = ContentOf<Button>(harness, std::string("Tile"));
  const auto content = button.SetContent(std::make_unique<Label>("Custom"));
  Expect(content.has_value());
  harness.App().Post([&button] { Expect(button.SetText("Back").has_value()); });

  Expect(harness.Run({Messages()}) == 1);

  const auto adds = SentOf<app::NodeAdd>(harness.Platform());
  // The button, its text 2, then the content 3 (the id of the text is free).
  Expect(adds.size() >= 3);
  Expect(adds.size() < 3 ||
         (adds.at(2).parent == 1 && adds.at(2).kind == app::NodeKind::kText));
  Expect(harness.Platform().Count<app::NodeRemove>() >= 1);
  Expect(LastFor<app::SetButton>(harness.Platform(), 1).item.label == "Back");
}

// Covers: desktop R68: a control under a button is refused with
// `kControlUnderButton`, the old content stays, and the new one is destroyed.
void TestAControlInAButtonsContentIsRefusedAndTheTextStays() {
  Harness harness;
  Button &button = ContentOf<Button>(harness, std::string("Tile"));

  const auto refused = button.SetContent(std::make_unique<Button>("Inner"));
  Expect(Is(refused, Error::kControlUnderButton));
  auto row = std::make_unique<Box>();
  Expect(row->Add(std::make_unique<TextField>()).has_value());
  Expect(Is(button.SetContent(std::move(row)), Error::kControlUnderButton));

  Expect(harness.Run() == 1);

  // Only the button and its text were ever sent.
  Expect(SentOf<app::NodeAdd>(harness.Platform()).size() == 2);
  Expect(harness.Platform().Count<app::NodeRemove>() == 0);
}

// A widget of one box that takes presses, as a pointer area and a slider are.
class Pressable final : public Widget {
 public:
  Pressable() : Widget(std::make_unique<WidgetNode>(Kind::kBox, Look())) {
    NameClass("Pressable");
  }
  Pressable(const Pressable &) = delete;
  Pressable &operator=(const Pressable &) = delete;
  Pressable(Pressable &&) = delete;
  Pressable &operator=(Pressable &&) = delete;
  ~Pressable() override { LeaveParent(); }

  [[nodiscard]] WidgetNode &Events() { return Node(); }

 private:
  static Properties Look() {
    Properties look = BoxLook(Axis::kRow);
    look.pointer_buttons = 1;
    return look;
  }
};

// Covers: canvas-slider R9: a window tells the toolkit of a pressed box that
// left it, so the press ends even when the box joins again in the same turn.
void TestAPressedBoxThatLeavesAWindowAndJoinsAgainIsCancelled() {
  Harness harness;
  Box &box = ContentOf<Box>(harness);
  auto added = box.Add(std::make_unique<Pressable>());
  Expect(added.has_value());
  WidgetNode &node = added->get().Events();
  std::vector<app::BoxPointerKind> heard;
  node.OnPointer([&heard, &node](const PointerInput &input) {
    heard.push_back(input.kind);
    NodeState &state = node.State();
    NodeState *parent = state.Parent();
    if (input.kind == app::BoxPointerKind::kPress) {
      WindowModel *window = state.Window();
      parent->Release(state);
      // Once the removal is sent, the box may get its old id back.
      (void)window->Flush();
      Expect(parent->Adopt(state).has_value());
    }
  });

  Expect(harness.Run({Messages(app::BoxPointer{
             .window = 1, .node = 2, .kind = app::BoxPointerKind::kPress})}) ==
         1);
  Expect((heard ==
          std::vector<app::BoxPointerKind>{app::BoxPointerKind::kPress,
                                           app::BoxPointerKind::kCancel}));
}

// Covers: canvas-slider R11, R19
void TestABoxThatTakesPressesIsRefusedInAButtonsContent() {
  Harness harness;
  Button &button = ContentOf<Button>(harness, std::string("Tile"));

  auto row = std::make_unique<Box>();
  auto inner = std::make_unique<Box>();
  Expect(inner->Add(std::make_unique<Pressable>()).has_value());
  Expect(row->Add(std::move(inner)).has_value());
  Expect(Is(button.SetContent(std::move(row)), Error::kControlUnderButton));

  Expect(harness.Run() == 1);
  Expect(SentOf<app::NodeAdd>(harness.Platform()).size() == 2);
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
  Expect(set.item.enabled && set.max_length == 1024);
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
  Expect(set.text == "hello" && set.max_length == 10 && !set.item.enabled);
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

// Edits the field 1 of the harness's window from `previous` to `text`, in a
// turn of its own.
void TypeIn(Harness &harness, const std::string &previous,
            const std::string &text) {
  InTurns(harness,
          {[] {}, [&] { EditField(harness, 1, 1, previous, text); }, [] {}});
}

void TestAnEditIsKeptAndItsAmendmentIsSent() {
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

  TypeIn(harness, "", "12ab");

  Expect(edits == std::vector<std::string>{"12ab"});
  Expect(field.Text() == "12");
  const auto sets = SentOf<app::SetField>(harness.Platform());
  Expect(sets.size() == 2);
  Expect(sets.at(1).text == "12");
}

void TestAnEditThatTheAppLeavesAloneSendsNothingBack() {
  Harness harness;
  TextField &field = ContentOf<TextField>(harness);
  field.OnEdited([](const std::string &) { return std::nullopt; });

  TypeIn(harness, "", "abc");

  Expect(field.Text() == "abc");
  Expect(SentOf<app::SetField>(harness.Platform()).size() == 1);
}

void TestAnEditWithNoHandlerIsKeptAndEnterReachesItsHandler() {
  Harness harness;
  const TextField &field = ContentOf<TextField>(harness);
  int submits = 0;

  TypeIn(harness, "", "xyz");
  Expect(field.Text() == "xyz");

  Harness second;
  TextField &other = ContentOf<TextField>(second);
  other.OnSubmitted([&submits] { ++submits; });
  InTurns(second, {[] {}, [&second] { SubmitField(second, 1, 1); }, [] {}});
  Expect(submits == 1);
}

void TestAnAmendmentThatBreaksARuleIsDroppedAndTheEditStands() {
  Harness harness;
  TextField &field = ContentOf<TextField>(harness);
  Expect(field.SetMaxLength(3).has_value());
  field.OnEdited([](const std::string &) {
    return std::optional<std::string>("way too long");
  });

  TypeIn(harness, "", "abc");

  Expect(field.Text() == "abc");
}

// Has `heard` take each focus change the field is told of.
void Hear(TextField &field, std::vector<bool> &heard) {
  field.OnFocusChanged([&heard](bool focused) { heard.push_back(focused); });
}

// Covers: files-app R37: a field's focus request is sent after the turn's
// other messages, and the field is told by `field-focus` that it has it.
void TestAFocusRequestIsSentAfterTheTurnsMessagesAndHeardBack() {
  Harness harness;
  TextField &field = ContentOf<TextField>(harness);
  std::vector<bool> heard;
  Hear(field, heard);
  Expect(!field.HasFocus());
  field.Focus();

  Expect(harness.Run({Messages(
             app::FieldFocus{.window = 1, .node = 1, .focused = true})}) == 1);

  const auto focus = SentOf<app::FocusField>(harness.Platform());
  Expect(focus.size() == 1 && focus.at(0).window == 1 && focus.at(0).node == 1);
  // The field's own message goes first, then the request, then the commit.
  const auto &sent = harness.Platform().Sent();
  std::size_t field_at = 0;
  std::size_t focus_at = 0;
  std::size_t commit_at = 0;
  for (std::size_t i = sent.size(); i > 0; --i) {
    const auto &message = sent.at(i - 1);
    if (std::holds_alternative<app::SetField>(message)) {
      field_at = i;
    } else if (std::holds_alternative<app::FocusField>(message)) {
      focus_at = i;
    } else if (std::holds_alternative<app::Commit>(message)) {
      commit_at = i;
    }
  }
  Expect(field_at != 0 && field_at < focus_at && focus_at < commit_at);
  Expect(field.HasFocus());
  Expect(heard == std::vector<bool>{true});
}

// Covers: files-app R44: the field hears each change and keeps the latest.
void TestAFieldHearsItLoseTheFocusAndKeepsTheLatest() {
  Harness harness;
  TextField &field = ContentOf<TextField>(harness);
  std::vector<bool> heard;
  Hear(field, heard);

  Expect(harness.Run({Messages(app::FieldFocus{
                          .window = 1, .node = 1, .focused = true}),
                      Messages(app::FieldFocus{
                          .window = 1, .node = 1, .focused = false})}) == 1);

  Expect((heard == std::vector<bool>{true, false}));
  Expect(!field.HasFocus());
}

// Covers: files-app R37: a field in no window, and a disabled one, ask
// nothing.
void TestAFieldInNoWindowOrDisabledAsksForNoFocus() {
  Harness harness;
  TextField &field = ContentOf<TextField>(harness);
  Expect(field.SetEnabled(false).has_value());
  field.Focus();
  TextField free;
  free.Focus();

  Expect(harness.Run() == 1);
  Expect(harness.Platform().Count<app::FocusField>() == 0);
}

// Covers: files-app R42: a field may stay out of first focus, which is sent
// with its other properties; it is in by default.
void TestAFieldSendsWhetherItMayTakeTheFirstFocus() {
  Harness harness;
  TextField &field = ContentOf<TextField>(harness);
  Expect(LastFor<app::SetField>(harness.Platform(), 1).first_focus);
  field.SetFirstFocus(false);

  Expect(harness.Run() == 1);

  Expect(!LastFor<app::SetField>(harness.Platform(), 1).first_focus);
}

// Covers: files-app R43: a window asks, with the turn's messages, that it
// have no focused control.
void TestAWindowAsksForNoFocusedControl() {
  Harness harness;
  Window &window = harness.MakeWindow();
  const auto content = window.SetContent(std::make_unique<TextField>());
  Expect(content.has_value());
  window.ClearFocus();

  Expect(harness.Run() == 1);

  const auto cleared = SentOf<app::ClearFocus>(harness.Platform());
  Expect(cleared.size() == 1 && cleared.at(0).window == 1);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)

int main() {
  TestALabelHasTheBodyLookTheLabelRoleAndItsTextAsItsLabel();
  TestALabelsSettersSendTheValuesOfTheInterface();
  TestALabelStaysWhatTheAppSetItToAfterTheTextChanges();
  TestALongTextIsRefusedAndALongLabelIsCutAtACodePoint();
  TestALabelWithAnOverlongTextIsRefusedWhenItJoinsAWindow();
  TestALabelLinkedToASwitchNamesItsTrack();
  TestAButtonIsAButtonWithItsTextInsideCentred();
  TestAButtonsTextAndEnabledStateCanChange();
  TestAClickOnAButtonRunsItsHandlerOnce();
  TestAClickHandlerThatTakesTheCountIsGivenIt();
  TestAClickHandlerIsGivenTheModifiersAndTheLastHandlerRuns();
  TestAHandlerThatChangesAWidgetSendsItInTheSameTransaction();
  TestAButtonHearsThePointerComeAndGoOnlyWhileItAsks();
  TestAButtonsFillRadiusAndPaddingAreSent();
  TestAButtonsContentReplacesItsTextAndSetTextReplacesTheContent();
  TestAControlInAButtonsContentIsRefusedAndTheTextStays();
  TestABoxThatTakesPressesIsRefusedInAButtonsContent();
  TestAPressedBoxThatLeavesAWindowAndJoinsAgainIsCancelled();
  TestAFieldHasTheFieldLookTheRoleAndItsPlaceholderAsItsLabel();
  TestAFieldsSettersSendTheValuesOfTheInterface();
  TestATextPastTheMaximumLengthAndAMaximumBelowTheTextAreRefused();
  TestAnEditIsKeptAndItsAmendmentIsSent();
  TestAnEditThatTheAppLeavesAloneSendsNothingBack();
  TestAnEditWithNoHandlerIsKeptAndEnterReachesItsHandler();
  TestAnAmendmentThatBreaksARuleIsDroppedAndTheEditStands();
  TestAFocusRequestIsSentAfterTheTurnsMessagesAndHeardBack();
  TestAFieldHearsItLoseTheFocusAndKeepsTheLatest();
  TestAFieldInNoWindowOrDisabledAsksForNoFocus();
  TestAFieldSendsWhetherItMayTakeTheFirstFocus();
  TestAWindowAsksForNoFocusedControl();
  return check_status();
}
