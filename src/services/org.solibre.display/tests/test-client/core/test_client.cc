// Covers: scene-workers R49, R50; toolkit-demo R9, R65
//
// The test client: the window it makes, how it answers its worker's session,
// and what a click, a key and a close do to its count, its field and its
// window.
#include "core/client.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "protocol/app.h"

// The numbers are R49's boxes and the cases' keys.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Client;
using solibre::display::ClientMessage;
using solibre::display::ClientStep;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;
namespace d = solibre::display;

constexpr int kSwatchFd = 41;
constexpr std::uint32_t kBackSpace = 0xFF08;

// The message of a type, the one for a node when there are several, or a
// default one when the transaction holds none (a case checks the count).
template <typename Message>
std::vector<Message> Of(const std::vector<ClientMessage> &messages) {
  std::vector<Message> found;
  for (const ClientMessage &message : messages) {
    if (const auto *one = std::get_if<Message>(&message)) {
      found.push_back(*one);
    }
  }
  return found;
}

template <typename Message>
Message ForNode(const std::vector<ClientMessage> &messages,
                std::uint32_t node) {
  for (const Message &message : Of<Message>(messages)) {
    if (message.node == node) {
      return message;
    }
  }
  return {};
}

bool EndsWithCommit(const std::vector<ClientMessage> &messages) {
  return !messages.empty() &&
         std::holds_alternative<app::Commit>(messages.back());
}

// A client that has not heard its worker yet.
Client Fresh() { return {"Notes", kSwatchFd}; }

// A client that has heard its worker's `hello`, as every case but the first
// message's needs.
Client Notes() {
  Client client = Fresh();
  Expect(!client.Handle(app::Hello{.min_version = 12, .max_version = 12})
              .exit.has_value());
  return client;
}

app::FromWorker Click(std::uint32_t window = 1,
                      std::uint32_t region = d::kButtonRegion,
                      app::RegionKind kind = app::RegionKind::kClicked) {
  return app::Region{.window = window, .region = region, .kind = kind};
}

app::FromWorker KeyPress(std::string text, std::uint32_t keysym = 0x61,
                         bool pressed = true, std::uint32_t window = 1) {
  return app::Key{.window = window,
                  .keysym = keysym,
                  .text = std::move(text),
                  .pressed = pressed};
}

std::string Typed(Client &client, const std::string &text) {
  (void)client.Handle(KeyPress(text));
  return client.Typed();
}

void TestTheWindowIsCreatedWithItsTitleAndSizeAndCommitted() {
  const std::vector<ClientMessage> window = Notes().Window();
  const auto create = Of<app::CreateWindow>(window);
  Expect(create.size() == 1);
  Expect(create.at(0).window == 1);
  Expect(create.at(0).title == "Notes");
  Expect(create.at(0).width == 320);
  Expect(create.at(0).height == 200);
  // Fixed in size, with its size as the minimum (R9).
  Expect(!create.at(0).resizable);
  Expect(create.at(0).min_width == 320);
  Expect(create.at(0).min_height == 200);
  Expect(std::holds_alternative<app::CreateWindow>(window.front()));
  Expect(EndsWithCommit(window));
  Expect(Of<app::Commit>(window).size() == 1);
}

void TestTheRootIsFilledWithTheCardsFill() {
  const auto root = ForNode<app::SetBox>(Notes().Window(), 0);
  Expect(root.container.fill == "card.fill");
  Expect(root.window == 1);
}

// R9: every box is placed as version 1 did, under a root that is `none`.
void TestEveryBoxIsPlacedUnderARootOfDirectionNone() {
  const std::vector<ClientMessage> window = Notes().Window();
  const auto root = ForNode<app::SetBox>(window, 0);
  Expect(root.direction == app::Direction::kNone);
  for (const std::uint32_t node : {d::kButton, d::kField}) {
    const auto box = ForNode<app::SetBox>(window, node);
    Expect(box.direction == app::Direction::kNone);
    Expect(box.item.width >= 0 && box.item.height >= 0);
  }
  // Nothing else of version 2 is set: every message keeps its defaults.
  Expect(root.item.opacity == 255 && root.item.shrink == 1);
  Expect(root.item.max_width == -1);
}

// R9: each `ping` is answered with its `pong`.
void TestEachPingIsAnsweredWithItsPong() {
  Client client = Notes();
  for (const std::uint32_t serial : {0U, 1U, 0xFFFFFFFFU}) {
    const ClientStep step = client.Handle(app::Ping{serial});
    Expect(step.send.size() == 1);
    Expect(!step.exit.has_value());
    const auto pongs = Of<app::Pong>(step.send);
    Expect(pongs.size() == 1 && pongs.at(0).serial == serial);
  }
}

void TestEachNodesParentIsAddedBeforeIt() {
  const std::vector<ClientMessage> window = Notes().Window();
  const auto adds = Of<app::NodeAdd>(window);
  Expect(adds.size() == 8);
  std::vector<std::uint32_t> seen = {0};
  for (const app::NodeAdd &add : adds) {
    bool parent_known = false;
    for (const std::uint32_t known : seen) {
      parent_known = parent_known || known == add.parent;
    }
    Expect(parent_known);
    seen.push_back(add.node);
  }
}

void TestTheHeadingGreetsFromTheTitle() {
  const auto heading = ForNode<app::SetText>(Notes().Window(), d::kHeading);
  Expect(heading.text == "Hello from Notes");
  Expect(heading.item.x == 16);
  Expect(heading.item.y == 16);
  Expect(heading.item.width == 288);
  Expect(heading.item.height == 24);
  Expect(heading.font == "font.body");
  Expect(heading.colour == "text.title");
}

void TestTheButtonIsABoxWithACentredLabelAndARegionOfItsBox() {
  const std::vector<ClientMessage> window = Notes().Window();
  const auto button = ForNode<app::SetBox>(window, d::kButton);
  Expect(button.item.x == 16);
  Expect(button.item.y == 56);
  Expect(button.item.width == 120);
  Expect(button.item.height == 36);
  Expect(button.container.fill == "button.fill");
  Expect(button.container.radius == "button.radius");
  const auto label = ForNode<app::SetText>(window, d::kButtonText);
  Expect(label.text == "Click");
  Expect(label.align == app::TextAlign::kCentre);
  Expect(label.item.width == 120);
  Expect(label.item.height == 36);
  Expect(label.colour == "button.text");
  const auto region = ForNode<app::SetRegion>(window, d::kButtonRegion);
  Expect(region.item.x == 16);
  Expect(region.item.width == 120);
}

void TestTheLabelIsTheButtonsChildAndTheRegionTheRootsChild() {
  const auto adds = Of<app::NodeAdd>(Notes().Window());
  std::uint32_t label_parent = 99;
  std::uint32_t region_parent = 99;
  for (const app::NodeAdd &add : adds) {
    label_parent = add.node == d::kButtonText ? add.parent : label_parent;
    region_parent = add.node == d::kButtonRegion ? add.parent : region_parent;
  }
  Expect(label_parent == d::kButton);
  Expect(region_parent == 0);
}

void TestTheCountReadsClicksAndItsTextIsSecondary() {
  const auto count = ForNode<app::SetText>(Notes().Window(), d::kCount);
  Expect(count.text == "Clicks: 0");
  Expect(count.item.x == 152);
  Expect(count.item.y == 62);
  Expect(count.item.width == 152);
  Expect(count.item.height == 24);
  Expect(count.colour == "text.secondary");
}

// The field's text node is at (8, 6) of 272 by 24, in the body colour.
void ExpectTheFieldsTextPlace(const app::SetText &text) {
  Expect(text.item.x == 8);
  Expect(text.item.y == 6);
  Expect(text.item.width == 272);
  Expect(text.item.height == 24);
  Expect(text.colour == "text.body");
}

void TestTheFieldIsABorderedBoxWithItsTypedTextBelow() {
  const std::vector<ClientMessage> window = Notes().Window();
  const auto field = ForNode<app::SetBox>(window, d::kField);
  Expect(field.item.x == 16);
  Expect(field.item.y == 108);
  Expect(field.item.width == 288);
  Expect(field.item.height == 36);
  Expect(field.container.fill == "field.fill");
  Expect(field.container.border == "field.border");
  Expect(field.container.border_width == 1);
  Expect(field.container.radius == "field.radius");
  ExpectTheFieldsTextPlace(ForNode<app::SetText>(window, d::kFieldText));
}

void TestTheSwatchBorrowsItsDescriptorAndHasItsPixelSize() {
  const auto swatch = ForNode<app::SetSurfaceOut>(Notes().Window(), d::kSwatch);
  Expect(swatch.item.x == 240);
  Expect(swatch.item.y == 152);
  Expect(swatch.item.width == 64);
  Expect(swatch.item.height == 32);
  Expect(swatch.pixels.fd == kSwatchFd);
  Expect(swatch.pixels.bytes == std::uint64_t{64} * 32 * 4);
  Expect(swatch.pixel_width == 64);
  Expect(swatch.pixel_height == 32);
  Expect(swatch.stride == 256);
}

void TestTheSwatchsPixelsAreFourColumnsOfSixteen() {
  const std::vector<std::uint32_t> pixels = d::SwatchPixels();
  Expect(pixels.size() == 2048);
  Expect(pixels.at(0) == 0xE04040);
  Expect(pixels.at(15) == 0xE04040);
  Expect(pixels.at(16) == 0x40A040);
  Expect(pixels.at(32) == 0x4060E0);
  Expect(pixels.at(48) == 0x202020);
  Expect(pixels.at(63) == 0x202020);
  // Every row is the same.
  Expect(pixels.at(2004) == 0x40A040);
}

void TestASessionIsAnsweredWithAHelloAndTheJoinThenTheWindow() {
  Client client = Notes();
  const ClientStep step = client.Handle(app::Session{0});
  Expect(!step.exit.has_value());
  Expect(step.send.size() > 3);
  Expect(std::holds_alternative<app::Hello>(step.send.at(0)));
  Expect(std::holds_alternative<app::Join>(step.send.at(1)));
  Expect(std::holds_alternative<app::CreateWindow>(step.send.at(2)));
  Expect(EndsWithCommit(step.send));
  const auto hello = Of<app::Hello>(step.send).at(0);
  Expect(hello.min_version == app::kMinVersion);
  Expect(hello.max_version == app::kMaxVersion);
  Expect(Of<app::Join>(step.send).at(0).session == 0);
}

void TestALaterSessionJoinsWithItsNumberAndMakesTheWindowAgainAsItIs() {
  Client client = Notes();
  (void)client.Handle(Click());
  (void)client.Handle(Click());
  (void)client.Handle(Click());
  (void)client.Handle(KeyPress("a"));
  (void)client.Handle(KeyPress("b"));
  const ClientStep step = client.Handle(app::Session{2});
  Expect(Of<app::Join>(step.send).at(0).session == 2);
  Expect(ForNode<app::SetText>(step.send, d::kCount).text == "Clicks: 3");
  Expect(ForNode<app::SetText>(step.send, d::kFieldText).text == "ab");
  Expect(ForNode<app::SetBox>(step.send, d::kButton).container.fill ==
         "button.fill.pressed");
  Expect(Of<app::CreateWindow>(step.send).size() == 1);
  Expect(EndsWithCommit(step.send));
}

void TestAClickedButtonAddsOneToTheCountAndCommitsTheCountAndTheFillTogether() {
  Client client = Notes();
  const ClientStep step = client.Handle(Click());
  Expect(client.Clicks() == 1);
  Expect(step.send.size() == 3);
  Expect(ForNode<app::SetText>(step.send, d::kCount).text == "Clicks: 1");
  Expect(ForNode<app::SetBox>(step.send, d::kButton).container.fill ==
         "button.fill.pressed");
  Expect(EndsWithCommit(step.send));
  Expect(Of<app::Commit>(step.send).size() == 1);
}

void TestTheFillGoesBackAfterAnotherClick() {
  Client client = Notes();
  (void)client.Handle(Click());
  const ClientStep second = client.Handle(Click());
  Expect(client.Clicks() == 2);
  Expect(ForNode<app::SetText>(second.send, d::kCount).text == "Clicks: 2");
  Expect(ForNode<app::SetBox>(second.send, d::kButton).container.fill ==
         "button.fill");
  // The button box is set whole: its place and look are as at the start.
  const auto button = ForNode<app::SetBox>(second.send, d::kButton);
  Expect(button.item.x == 16);
  Expect(button.container.radius == "button.radius");
}

void TestOnlyAClickOfTheButtonsRegionInItsWindowCounts() {
  Client client = Notes();
  Expect(client.Handle(Click(1, d::kButtonRegion, app::RegionKind::kPressed))
             .send.empty());
  Expect(client.Handle(Click(1, d::kButtonRegion, app::RegionKind::kReleased))
             .send.empty());
  Expect(client.Handle(Click(1, d::kButtonRegion + 1)).send.empty());
  Expect(client.Handle(Click(2)).send.empty());
  Expect(client.Clicks() == 0);
}

void TestAPrintableKeyAppendsItsTextAndCommitsTheField() {
  Client client = Notes();
  const ClientStep step = client.Handle(KeyPress("x"));
  Expect(client.Typed() == "x");
  Expect(step.send.size() == 2);
  Expect(ForNode<app::SetText>(step.send, d::kFieldText).text == "x");
  Expect(EndsWithCommit(step.send));
  Expect(Typed(client, "yz") == "xyz");
}

void TestTheFieldsTextNodeIsSetWholeWithItsPlace() {
  Client client = Notes();
  const auto text =
      ForNode<app::SetText>(client.Handle(KeyPress("x")).send, d::kFieldText);
  ExpectTheFieldsTextPlace(text);
  Expect(text.font == "font.body");
}

void TestAKeyThatIsNotAPrintablePressChangesNothing() {
  Client client = Notes();
  Expect(client.Handle(KeyPress("x", 0x78, false)).send.empty());
  Expect(client.Handle(KeyPress("")).send.empty());
  Expect(client.Handle(KeyPress("\x01")).send.empty());
  Expect(client.Handle(KeyPress("\x7f")).send.empty());
  Expect(client.Handle(KeyPress("a\x1b")).send.empty());
  Expect(client.Handle(KeyPress("\xC2\x85")).send.empty());
  Expect(client.Handle(KeyPress("x", 0x78, true, 2)).send.empty());
  Expect(client.Typed().empty());
}

void TestACodePointBeyondTheC1ControlsIsPrintable() {
  Client client = Notes();
  Expect(Typed(client, "\xC2\xA0") == "\xC2\xA0");
  Expect(Typed(client, "\xC3\xA9") == "\xC2\xA0\xC3\xA9");
  Expect(Typed(client, "\xE2\x82\xAC") == "\xC2\xA0\xC3\xA9\xE2\x82\xAC");
}

void TestTheFieldHoldsAtMost32CodePoints() {
  Client client = Notes();
  for (int i = 0; i < 31; ++i) {
    (void)client.Handle(KeyPress("a"));
  }
  Expect(client.Typed().size() == 31);
  // One more fits whole, a longer text is cut at the limit, and then none.
  const ClientStep cut = client.Handle(KeyPress("bcd"));
  Expect(client.Typed().size() == 32);
  Expect(client.Typed().back() == 'b');
  Expect(ForNode<app::SetText>(cut.send, d::kFieldText).text.size() == 32);
  Expect(client.Handle(KeyPress("e")).send.empty());
  Expect(client.Typed().size() == 32);
}

void TestTheLimitCountsCodePointsNotBytes() {
  Client client = Notes();
  for (int i = 0; i < 31; ++i) {
    (void)client.Handle(KeyPress("\xE2\x82\xAC"));
  }
  Expect(client.Typed().size() == 93);
  (void)client.Handle(KeyPress("\xC3\xA9\xC3\xA9"));
  // Room for one more code point only.
  Expect(client.Typed().size() == 95);
}

void TestBackSpaceRemovesTheLastCodePoint() {
  Client client = Notes();
  (void)client.Handle(KeyPress("a"));
  (void)client.Handle(KeyPress("\xE2\x82\xAC"));
  const ClientStep step = client.Handle(KeyPress("\b", kBackSpace));
  Expect(client.Typed() == "a");
  Expect(ForNode<app::SetText>(step.send, d::kFieldText).text == "a");
  Expect(EndsWithCommit(step.send));
  (void)client.Handle(KeyPress("", kBackSpace));
  Expect(client.Typed().empty());
}

void TestBackSpaceOnAnEmptyFieldOrAReleaseChangesNothing() {
  Client client = Notes();
  Expect(client.Handle(KeyPress("\b", kBackSpace)).send.empty());
  (void)client.Handle(KeyPress("a"));
  Expect(client.Handle(KeyPress("\b", kBackSpace, false)).send.empty());
  Expect(client.Typed() == "a");
}

void TestACloseRemovesTheWindowAndExits() {
  Client client = Notes();
  const ClientStep step = client.Handle(app::Close{1});
  Expect(step.exit == std::optional<int>(0));
  Expect(step.send.size() == 2);
  Expect(Of<app::DestroyWindow>(step.send).at(0).window == 1);
  Expect(EndsWithCommit(step.send));
}

void TestACloseOfAnotherWindowIsIgnored() {
  Client client = Notes();
  const ClientStep step = client.Handle(app::Close{2});
  Expect(!step.exit.has_value());
  Expect(step.send.empty());
}

void TestAHelloOfACommonVersionIsAnsweredWithNothing() {
  Client client = Notes();
  const ClientStep step =
      client.Handle(app::Hello{.min_version = 12, .max_version = 12});
  Expect(step.send.empty());
  Expect(!step.exit.has_value());
}

void TestAHelloWithNoCommonVersionEndsItWithAProblem() {
  Client client = Notes();
  const ClientStep step =
      client.Handle(app::Hello{.min_version = 13, .max_version = 14});
  Expect(step.exit == std::optional<int>(1));
  Expect(step.problem == "no common version");
}

void TestTheFirstMessageMustBeAHelloOfACommonVersion() {
  for (const app::FromWorker &first :
       {app::FromWorker{app::Session{0}}, app::FromWorker{Click()},
        app::FromWorker{app::Close{1}}}) {
    Client client = Fresh();
    const ClientStep step = client.Handle(first);
    Expect(step.exit == std::optional<int>(1));
    Expect(step.problem == "expected hello");
    Expect(step.send.empty());
  }
  Client none = Fresh();
  const ClientStep step =
      none.Handle(app::Hello{.min_version = 13, .max_version = 14});
  Expect(step.exit == std::optional<int>(1));
  Expect(step.problem == "no common version");
  Client good = Fresh();
  Expect(!good.Handle(app::Hello{.min_version = 12, .max_version = 12})
              .exit.has_value());
}

void TestOnlyTheFirstMessageHasToBeAHello() {
  Client client = Fresh();
  Expect(!client.Handle(app::Hello{.min_version = 12, .max_version = 12})
              .exit.has_value());
  Expect(!client.Handle(app::Focus{.window = 1, .focused = true})
              .exit.has_value());
}

// The title is the one argument after the program's name, of 1 to 64 bytes.
void TestTheTitleIsOneArgumentOfOneToSixtyFourBytes() {
  const std::string longest(64, 'x');
  const std::string too_long(65, 'x');
  const char *const program = "test-client";
  using Arguments = std::vector<const char *>;
  Expect(d::TitleOf(Arguments{program, "Notes"}) == "Notes");
  Expect(d::TitleOf(Arguments{program, "a"}) == "a");
  Expect(d::TitleOf(Arguments{program, longest.c_str()}) == longest);
  Expect(!d::TitleOf(Arguments{program, too_long.c_str()}).has_value());
  Expect(!d::TitleOf(Arguments{program, ""}).has_value());
  Expect(!d::TitleOf(Arguments{program}).has_value());
  Expect(!d::TitleOf(Arguments{}).has_value());
  Expect(!d::TitleOf(Arguments{program, "a", "b"}).has_value());
}

void TestAFocusChangeIsIgnored() {
  Client client = Notes();
  const ClientStep step =
      client.Handle(app::Focus{.window = 1, .focused = true});
  Expect(step.send.empty());
  Expect(!step.exit.has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheFirstMessageMustBeAHelloOfACommonVersion();
  TestOnlyTheFirstMessageHasToBeAHello();
  TestTheTitleIsOneArgumentOfOneToSixtyFourBytes();
  TestTheWindowIsCreatedWithItsTitleAndSizeAndCommitted();
  TestTheRootIsFilledWithTheCardsFill();
  TestEveryBoxIsPlacedUnderARootOfDirectionNone();
  TestEachPingIsAnsweredWithItsPong();
  TestEachNodesParentIsAddedBeforeIt();
  TestTheHeadingGreetsFromTheTitle();
  TestTheButtonIsABoxWithACentredLabelAndARegionOfItsBox();
  TestTheLabelIsTheButtonsChildAndTheRegionTheRootsChild();
  TestTheCountReadsClicksAndItsTextIsSecondary();
  TestTheFieldIsABorderedBoxWithItsTypedTextBelow();
  TestTheSwatchBorrowsItsDescriptorAndHasItsPixelSize();
  TestTheSwatchsPixelsAreFourColumnsOfSixteen();
  TestASessionIsAnsweredWithAHelloAndTheJoinThenTheWindow();
  TestALaterSessionJoinsWithItsNumberAndMakesTheWindowAgainAsItIs();
  TestAClickedButtonAddsOneToTheCountAndCommitsTheCountAndTheFillTogether();
  TestTheFillGoesBackAfterAnotherClick();
  TestOnlyAClickOfTheButtonsRegionInItsWindowCounts();
  TestAPrintableKeyAppendsItsTextAndCommitsTheField();
  TestTheFieldsTextNodeIsSetWholeWithItsPlace();
  TestAKeyThatIsNotAPrintablePressChangesNothing();
  TestACodePointBeyondTheC1ControlsIsPrintable();
  TestTheFieldHoldsAtMost32CodePoints();
  TestTheLimitCountsCodePointsNotBytes();
  TestBackSpaceRemovesTheLastCodePoint();
  TestBackSpaceOnAnEmptyFieldOrAReleaseChangesNothing();
  TestACloseRemovesTheWindowAndExits();
  TestACloseOfAnotherWindowIsIgnored();
  TestAHelloOfACommonVersionIsAnsweredWithNothing();
  TestAHelloWithNoCommonVersionEndsItWithAProblem();
  TestAFocusChangeIsIgnored();
  return check_status();
}
