// Covers: toolkit-parts R51; toolkit-demo R51, R52, R54, R56, R76; desktop R49,
// R67; text-editor R4, R10, R12; files-app R37, R38, R42, R43
//
// One window's nodes as the toolkit holds them: ids from a free list, each
// node's record, the order of its children, what a flush sends, what a replay
// sends, and every rule a change can break refused before it changes anything.
#include "core/window_model.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support.h"
#include "core/area_out.h"
#include "core/edits.h"
#include "core/node_state.h"
#include "core/ports.h"
#include "protocol/app.h"
#include "scene/limits.h"
#include "scene/rules.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/types.h"

// The numbers are the spec's limits and ids.
// jscpd:ignore-start (each file names the symbols it uses)
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
namespace scene = solibre::display::scene;
using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::Size;
using solibre::toolkit::detail::AreaOut;
using solibre::toolkit::detail::NodeState;
using solibre::toolkit::detail::Outbound;
using solibre::toolkit::detail::PendingChanges;
using solibre::toolkit::detail::Placement;
using solibre::toolkit::detail::Properties;
using solibre::toolkit::detail::WindowKind;
using solibre::toolkit::detail::WindowModel;
using solibre::toolkit::detail::WindowSpec;
using solibre::toolkit::testing::As;
using solibre::toolkit::testing::CountOf;
// jscpd:ignore-end
using solibre::toolkit::testing::FakePixels;
using solibre::toolkit::testing::FakeTextMemory;
using solibre::toolkit::testing::FakeWindowEvents;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::MakeNode;
using solibre::toolkit::testing::TakeFocus;
using solibre::toolkit::testing::TakePresses;
// jscpd:ignore-start (each file names the symbols it uses)
using solibre::toolkit::testing::SeedArea;
// jscpd:ignore-end
using solibre::toolkit::testing::TitledSpec;
namespace edit = solibre::toolkit::detail::edit;
using scene::Kind;
using Node = std::unique_ptr<NodeState>;

// A window model with its events and its shared change count.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Window {
  PendingChanges pending;
  FakeWindowEvents events;
  WindowModel model{1, TitledSpec(), &events, pending};

  // Sends what is pending, as the loop does at the end of a turn.
  auto Send() {
    auto out = model.Flush();
    pending.Reset();
    return out;
  }

  // Joins `node` under the root, and sends what that made pending.
  auto SendAfterAdopting(NodeState &node) {
    Expect(model.Root().Adopt(node).has_value());
    return Send();
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// A new node of the kind, joined under `parent`.
Node Add(NodeState &parent, Kind kind) {
  Node node = MakeNode(kind);
  Expect(parent.Adopt(*node).has_value());
  return node;
}

bool Refused(const std::expected<void, Error> &result, Error error) {
  return !result.has_value() && result.error() == error;
}

void TestTheFirstFlushCreatesTheWindowAndSetsItsRoot() {
  Window window;
  const auto out = window.Send();

  Expect(out.size() == 2);
  Expect(Is<app::CreateWindow>(out.at(0)));
  const auto &create = As<app::CreateWindow>(out.at(0));
  Expect(create.window == 1);
  Expect(create.title == "Title");
  Expect(create.width == 400 && create.height == 300);
  Expect(create.min_width == 200 && create.min_height == 100);
  Expect(create.resizable);
  Expect(Is<app::SetBox>(out.at(1)));
  Expect(As<app::SetBox>(out.at(1)).node == 0);
  Expect(As<app::SetBox>(out.at(1)).window == 1);
  Expect(window.model.Created());
  Expect(window.Send().empty());
  Expect(!window.model.Dirty());
}

void TestANewNodeIsAddedThenSetWithTheNextId() {
  Window window;
  (void)window.Send();
  const Node first = Add(window.model.Root(), Kind::kBox);
  const Node second = Add(window.model.Root(), Kind::kText);

  Expect(first->Id() == 1);
  Expect(second->Id() == 2);
  Expect(first->Window() == &window.model);
  Expect(window.model.Find(2) == second.get());
  Expect(window.model.Find(3) == nullptr);
  const auto out = window.Send();
  Expect(out.size() == 4);
  Expect(Is<app::NodeAdd>(out.at(0)));
  Expect(As<app::NodeAdd>(out.at(0)).node == 1);
  Expect(As<app::NodeAdd>(out.at(0)).parent == 0);
  Expect(As<app::NodeAdd>(out.at(0)).kind == app::NodeKind::kBox);
  Expect(As<app::NodeAdd>(out.at(0)).before == 0);
  Expect(Is<app::SetBox>(out.at(1)));
  Expect(As<app::NodeAdd>(out.at(2)).kind == app::NodeKind::kText);
  Expect(Is<app::SetText>(out.at(3)));
}

void TestAParentIsAnnouncedBeforeItsChildren() {
  Window window;
  (void)window.Send();
  const Node outer = Add(window.model.Root(), Kind::kBox);
  const Node inner = Add(*outer, Kind::kBox);
  const Node leaf = Add(*inner, Kind::kText);

  const auto out = window.Send();
  Expect(out.size() == 6);
  Expect(As<app::NodeAdd>(out.at(0)).node == outer->Id());
  Expect(As<app::NodeAdd>(out.at(2)).node == inner->Id());
  Expect(As<app::NodeAdd>(out.at(2)).parent == outer->Id());
  Expect(As<app::NodeAdd>(out.at(4)).node == leaf->Id());
  Expect(As<app::NodeAdd>(out.at(4)).parent == inner->Id());
}

void TestOnlyAChangedNodeIsSetAgain() {
  Window window;
  const Node box = Add(window.model.Root(), Kind::kBox);
  const Node other = Add(window.model.Root(), Kind::kBox);
  (void)window.Send();

  Expect(box->Edit([](Properties &p) { p.gap = "8"; }).has_value());
  const auto out = window.Send();
  Expect(out.size() == 1);
  Expect(Is<app::SetBox>(out.at(0)));
  Expect(As<app::SetBox>(out.at(0)).node == box->Id());
  Expect(As<app::SetBox>(out.at(0)).gap == "8");
  Expect(other->Props().gap.empty());
}

// What the turn's end sends, when that is one message of the type, or else a
// default one, which a test's checks then fail on.
template <typename Message>
Message OnlySent(Window &window) {
  const auto out = window.Send();
  const bool only = out.size() == 1 && Is<Message>(out.at(0));
  Expect(only);
  return only ? As<Message>(out.at(0)) : Message{};
}

// Covers: canvas-slider R5, R10
void TestABoxThatTakesPressesIsSetSo() {
  Window window;
  const Node box = Add(window.model.Root(), Kind::kBox);
  (void)window.Send();

  Expect(TakePresses(*box, 5, app::KeepDrags::kEvery).has_value());
  const auto set = OnlySent<app::SetBox>(window);
  Expect(set.pointer_buttons == 5);
  Expect(set.keep_drags == app::KeepDrags::kEvery);
}

// Covers: canvas-slider R12: the shares that draw a value are set all or none,
// so a full transaction leaves the old value drawn whole.
void TestSharesThatDoNotAllFitTheTransactionChangeNothing() {
  Window window;
  const Node one = Add(window.model.Root(), Kind::kBox);
  const Node two = Add(window.model.Root(), Kind::kBox);
  (void)window.Send();
  window.pending.Add(solibre::display::scene::kMaxChanges - 1);

  const std::array<edit::GrowShare, 2> shares{
      {{.node = one.get(), .grow = 1}, {.node = two.get(), .grow = 2}}};
  Expect(Refused(edit::SetGrowShares(shares), Error::kTooManyChanges));
  Expect(one->Props().item.grow == 0);
  Expect(two->Props().item.grow == 0);
}

// Covers: canvas-slider R17
void TestABoxMadeAControlIsSetSo() {
  Window window;
  const Node box = Add(window.model.Root(), Kind::kBox);
  const Node ringed = Add(*box, Kind::kBox);
  (void)window.Send();

  Expect(TakeFocus(*box).has_value());
  Expect(ringed->Edit([](Properties &record) { record.takes_ring = true; })
             .has_value());
  const auto out = window.Send();
  Expect(out.size() == 2);
  if (out.size() != 2) {
    return;
  }
  Expect(As<app::SetBox>(out.at(0)).focusable);
  Expect(!As<app::SetBox>(out.at(0)).takes_ring);
  Expect(As<app::SetBox>(out.at(1)).takes_ring);
}

// Covers: canvas-slider R20, R23
void TestAScrollViewsAxesAndCenterKeepingAreSetSo() {
  Window window;
  const Node scroll = Add(window.model.Root(), Kind::kScroll);
  (void)window.Send();

  Expect(edit::SetScrollsBoth(*scroll, true).has_value());
  Expect(edit::SetKeepsCenter(*scroll, true).has_value());
  const auto set = OnlySent<app::SetScroll>(window);
  Expect(set.axes == app::ScrollAxes::kBoth);
  Expect(set.keep_center);
}

// Covers: canvas-slider R5, R17, R20, R23
void TestAReplayCarriesTheBoxesAndScrollViewsSettings() {
  Window window;
  const Node box = Add(window.model.Root(), Kind::kBox);
  const Node scroll = Add(window.model.Root(), Kind::kScroll);
  Expect(TakePresses(*box, 1, app::KeepDrags::kEvery).has_value());
  Expect(TakeFocus(*box).has_value());
  Expect(box->Edit([](Properties &record) { record.takes_ring = true; })
             .has_value());
  Expect(edit::SetScrollsBoth(*scroll, true).has_value());
  Expect(edit::SetKeepsCenter(*scroll, true).has_value());
  (void)window.Send();

  bool box_set = false;
  bool scroll_set = false;
  for (const auto &message : window.model.Replay()) {
    if (Is<app::SetBox>(message) &&
        As<app::SetBox>(message).node == box->Id()) {
      const auto &set = As<app::SetBox>(message);
      box_set = set.pointer_buttons == 1 &&
                set.keep_drags == app::KeepDrags::kEvery && set.focusable &&
                set.takes_ring;
    }
    if (Is<app::SetScroll>(message)) {
      const auto &set = As<app::SetScroll>(message);
      scroll_set = set.axes == app::ScrollAxes::kBoth && set.keep_center;
    }
  }
  Expect(box_set);
  Expect(scroll_set);
}

void TestEachKindIsSetWithItsOwnMessage() {
  Window window;
  (void)window.Send();
  const Node button = Add(window.model.Root(), Kind::kButton);
  const Node field = Add(window.model.Root(), Kind::kField);
  const Node scroll = Add(window.model.Root(), Kind::kScroll);
  const Node list = Add(window.model.Root(), Kind::kList);
  const Node region = Add(window.model.Root(), Kind::kRegion);
  Expect(
      button->Edit([](Properties &p) { p.item.enabled = false; }).has_value());
  Expect(field
             ->Edit([](Properties &p) {
               p.text = "abc";
               p.placeholder = "hint";
               p.max_length = 10;
             })
             .has_value());
  Expect(list->Edit([](Properties &p) {
               p.rows = 5;
               p.row_height = 30;
             })
             .has_value());

  const auto out = window.Send();
  Expect(CountOf<app::NodeAdd>(out) == 5);
  Expect(CountOf<app::SetButton>(out) == 1);
  Expect(CountOf<app::SetField>(out) == 1);
  Expect(CountOf<app::SetScroll>(out) == 1);
  Expect(CountOf<app::SetList>(out) == 1);
  Expect(CountOf<app::SetRegion>(out) == 1);
  Expect(!As<app::SetButton>(out.at(1)).item.enabled);
  const auto &set_field = As<app::SetField>(out.at(3));
  Expect(set_field.text == "abc" && set_field.placeholder == "hint");
  Expect(set_field.max_length == 10);
  const auto &set_list = As<app::SetList>(out.at(7));
  Expect(set_list.rows == 5 && set_list.row_height == 30);
}

void TestATextAreaIsAddedSetAndItsTextSentOnce() {
  Window window;
  FakeTextMemory memory;
  (void)window.Send();
  Node area = Add(window.model.Root(), Kind::kTextArea);
  Expect(area->Edit([](Properties &p) {
               p.item.role = "text-area";
               p.container.fill = "text-area.fill";
               p.font = "font.mono";
               p.colour = "text.body";
               p.item.enabled = false;
             })
             .has_value());
  Expect(edit::SetAreaText(*area, "hello", memory).has_value());

  const auto out = window.Send();

  Expect(out.size() == 3);
  Expect(As<app::NodeAdd>(out.at(0)).kind == app::NodeKind::kTextArea);
  const auto &set = As<app::SetTextArea>(out.at(1));
  Expect(set.node == area->Id() && set.item.role == "text-area");
  Expect(set.container.fill == "text-area.fill" && set.font == "font.mono");
  Expect(set.colour == "text.body" && !set.item.enabled);
  const auto &text = As<app::SetAreaTextOut>(out.at(2));
  Expect(text.node == area->Id() && text.text.bytes == 5);
  Expect(out.at(2).pixels != nullptr);
  Expect(window.Send().empty());
}

void TestASetWhileOneIsOutstandingWaitsForTheAnswer() {
  Window window;
  FakeTextMemory memory;
  Node area = Add(window.model.Root(), Kind::kTextArea);
  Expect(edit::SetAreaText(*area, "first", memory).has_value());
  const auto first = window.Send();
  Expect(CountOf<app::SetAreaTextOut>(first) == 1);
  Expect(As<app::SetAreaTextOut>(first.at(first.size() - 1)).serial == 1);

  Expect(edit::SetAreaText(*area, "second", memory).has_value());
  Expect(edit::SetAreaText(*area, "third", memory).has_value());
  Expect(window.Send().empty());
  area->AnswerArea(std::nullopt);
  const auto out = window.Send();

  Expect(out.size() == 1);
  Expect(As<app::SetAreaTextOut>(out.at(0)).text.bytes == 5);
  Expect(As<app::SetAreaTextOut>(out.at(0)).serial == 2);
  Expect(window.Send().empty());
}

void TestAnAreaSetBeforeItJoinsIsSentWithItsAdd() {
  Window window;
  FakeTextMemory memory;
  Node area = MakeNode(Kind::kTextArea);
  Expect(edit::SetAreaText(*area, "ahead", memory).has_value());
  (void)window.Send();

  const auto out = window.SendAfterAdopting(*area);

  Expect(CountOf<app::NodeAdd>(out) == 1);
  Expect(CountOf<app::SetTextArea>(out) == 1);
  Expect(CountOf<app::SetAreaTextOut>(out) == 1);
}

// A text area with `text` typed into it, in a window that can seal it again.
Node EditedArea(Window &window, FakeTextMemory &memory,
                const std::string &text) {
  window.model.SetTextMemory(memory);
  Node area = Add(window.model.Root(), Kind::kTextArea);
  SeedArea(*area->Area(), text, memory);
  (void)window.Send();
  return area;
}

void TestAReplayGivesAnEditedAreaItsCopyAtSerialZero() {
  Window window;
  FakeTextMemory memory;
  const Node area = EditedArea(window, memory, "typed text");

  const auto out = window.model.Replay();

  Expect(CountOf<app::SetTextArea>(out) == 1);
  Expect(CountOf<app::SetAreaTextOut>(out) == 1);
  const auto &set = As<app::SetAreaTextOut>(out.at(out.size() - 1));
  Expect(set.node == area->Id() && set.text.bytes == 10);
  Expect(memory.sealed.back() == "typed text");
  Expect(area->Area()->Serial() == 0);
  Expect(!window.model.TakeTextLost());
}

void TestAnAreaThatLeavesAndJoinsAgainSendsItsCopyAgain() {
  Window window;
  FakeTextMemory memory;
  Node area = EditedArea(window, memory, "kept text");
  window.model.Root().Release(*area);
  (void)window.Send();

  const auto out = window.SendAfterAdopting(*area);

  Expect(CountOf<app::NodeAdd>(out) == 1);
  Expect(CountOf<app::SetAreaTextOut>(out) == 1);
  Expect(As<app::SetAreaTextOut>(out.at(out.size() - 1)).text.bytes == 9);
}

void TestACopyThatCannotBeSealedAgainIsLostAndSaid() {
  Window window;
  FakeTextMemory memory;
  const Node area = EditedArea(window, memory, "typed");
  memory.fail_seal = true;

  const auto out = window.model.Replay();

  Expect(CountOf<app::SetAreaTextOut>(out) == 0);
  Expect(window.model.TakeTextLost());
  Expect(!window.model.TakeTextLost());
}

void TestAnAreaSetCountsAsAChange() {
  Window window;
  FakeTextMemory memory;
  Node area = Add(window.model.Root(), Kind::kTextArea);
  (void)window.Send();
  const std::size_t before = window.pending.Count();

  Expect(edit::SetAreaText(*area, "x", memory).has_value());

  Expect(window.pending.Count() == before + 1);
}

AreaOut AreaChange(std::uint32_t serial, std::string text) {
  AreaOut out;
  out.change = true;
  out.serial = serial;
  out.after = serial - 1;
  out.start = 2;
  out.end = 4;
  out.caret = 2 + text.size();
  out.anchor = out.caret;
  out.text = std::move(text);
  return out;
}

// A text area the worker knows, in a window that can seal text.
Node SentArea(Window &window, FakeTextMemory &memory) {
  window.model.SetTextMemory(memory);
  Node area = Add(window.model.Root(), Kind::kTextArea);
  (void)window.Send();
  return area;
}

// The one `change-area-text` that `out` is, which is checked.
std::optional<app::ChangeAreaTextOut> OneAreaChange(
    const std::vector<Outbound> &out) {
  Expect(out.size() == 1);
  const bool one = out.size() == 1 && Is<app::ChangeAreaTextOut>(out.at(0));
  Expect(one);
  return one ? std::optional(As<app::ChangeAreaTextOut>(out.at(0)))
             : std::nullopt;
}

// Covers: file-tracking R40: an edit the toolkit made of a sent area's text
// goes out as `change-area-text` with the serial, the text it followed, the
// range, the inserted text and the caret and anchor after it, once.
void TestAnAreaChangeGoesOutAsChangeAreaText() {
  Window window;
  FakeTextMemory memory;
  const Node area = SentArea(window, memory);

  area->QueueAreaOut(AreaChange(5, "xyz"));
  const auto sent = OneAreaChange(window.Send());

  if (!sent) {
    return;
  }
  const auto &change = *sent;
  Expect(change.node == area->Id() && change.window == 1);
  Expect(change.serial == 5 && change.after == 4);
  Expect(change.start == 2 && change.end == 4 && change.text == "xyz");
  Expect(change.caret == 5 && change.anchor == 5);
  Expect(window.Send().empty());
}

// Covers: file-tracking R40: an insertion over 8,192 bytes goes in sealed
// memory with no inline text; one that cannot be sealed is lost, and said.
void TestALongAreaChangeGoesInSealedMemory() {
  Window window;
  FakeTextMemory memory;
  const Node area = SentArea(window, memory);
  const std::string long_text(8193, 'q');

  area->QueueAreaOut(AreaChange(5, long_text));
  const auto out = window.Send();

  const auto sent = OneAreaChange(out);
  if (!sent) {
    return;
  }
  Expect(sent->text.empty() && sent->text_memfd.bytes == 8193);
  Expect(out.at(0).pixels != nullptr && memory.sealed.back() == long_text);

  memory.fail_seal = true;
  area->QueueAreaOut(AreaChange(6, long_text));
  Expect(window.Send().empty());
  Expect(window.model.TakeTextLost());
}

// Covers: file-tracking R40: changes and carets go out in the order they were
// made; a caret that follows a caret replaces it.
void TestAreaMessagesGoOutInOrderWithOneCaretInARow() {
  Window window;
  FakeTextMemory memory;
  const Node area = SentArea(window, memory);

  area->QueueAreaOut(AreaChange(5, "a"));
  AreaOut caret;
  caret.caret = 1;
  caret.anchor = 1;
  area->QueueAreaOut(caret);
  caret.caret = 3;
  caret.anchor = 2;
  area->QueueAreaOut(caret);
  area->QueueAreaOut(AreaChange(6, "b"));
  const auto out = window.Send();

  Expect(out.size() == 3);
  if (out.size() != 3) {
    return;
  }
  Expect(Is<app::ChangeAreaTextOut>(out.at(0)));
  Expect(Is<app::SetCaret>(out.at(1)) && Is<app::ChangeAreaTextOut>(out.at(2)));
  Expect(As<app::SetCaret>(out.at(1)).caret == 3);
  Expect(As<app::SetCaret>(out.at(1)).anchor == 2);
  Expect(As<app::SetCaret>(out.at(1)).node == area->Id());
}

// Covers: file-tracking R40: an area the worker does not know yet sends its
// copy whole, which already holds the edits, and so none of them.
void TestAnAreaNotYetSentSendsNoQueuedChange() {
  Window window;
  FakeTextMemory memory;
  window.model.SetTextMemory(memory);
  Node area = MakeNode(Kind::kTextArea);
  (void)window.Send();
  area->QueueAreaOut(AreaChange(5, "xyz"));

  const auto out = window.SendAfterAdopting(*area);

  Expect(CountOf<app::NodeAdd>(out) == 1);
  Expect(CountOf<app::ChangeAreaTextOut>(out) == 0);
  Expect(CountOf<app::SetCaret>(out) == 0);
}

// Covers: file-tracking R40: each queued message counts as a change.
void TestAnAreaMessageCountsAsAChange() {
  Window window;
  FakeTextMemory memory;
  const Node area = SentArea(window, memory);
  const std::size_t before = window.pending.Count();

  area->QueueAreaOut(AreaChange(5, "a"));

  Expect(window.pending.Count() == before + 1);
}

// The `hover-events` of each `set-button` among the messages.
std::vector<bool> HoverFlags(const std::vector<Outbound> &out) {
  std::vector<bool> flags;
  for (const auto &outbound : out) {
    if (Is<app::SetButton>(outbound)) {
      flags.push_back(As<app::SetButton>(outbound).hover_events);
    }
  }
  return flags;
}

// Covers: desktop R26, R67: a button is sent with `hover-events` as set, and
// a change of that alone sends it again.
void TestAButtonIsSentWithItsHoverEvents() {
  Window window;
  (void)window.Send();
  const Node button = Add(window.model.Root(), Kind::kButton);
  Expect(HoverFlags(window.Send()) == (std::vector<bool>{false}));

  Expect(edit::SetHoverEvents(*button, true).has_value());
  const auto wanted = window.Send();
  Expect(wanted.size() == 1);
  Expect(HoverFlags(wanted) == (std::vector<bool>{true}));
  Expect(window.Send().empty());
  Expect(edit::SetHoverEvents(*button, false).has_value());
  Expect(HoverFlags(window.Send()) == (std::vector<bool>{false}));
}

void TestASurfaceIsSentWithItsSealedPixels() {
  Window window;
  (void)window.Send();
  const Node surface = Add(window.model.Root(), Kind::kSurface);
  const auto pixels = std::make_shared<const FakePixels>(9);
  Expect(surface
             ->Edit([&](Properties &p) {
               p.pixels = pixels;
               p.pixel_width = 4;
               p.pixel_height = 2;
             })
             .has_value());

  const auto out = window.Send();
  Expect(out.size() == 2);
  Expect(Is<app::NodeAdd>(out.at(0)));
  Expect(As<app::NodeAdd>(out.at(0)).kind == app::NodeKind::kSurface);
  const auto &set = As<app::SetSurfaceOut>(out.at(1));
  Expect(set.pixel_width == 4 && set.pixel_height == 2);
  Expect(set.stride == 16 && set.pixels.bytes == 32);
  Expect(out.at(1).pixels == pixels);
  Expect(out.at(1).pixels->Descriptor() == 9);
}

// Covers: desktop R41: a surface with alpha is sent with `alpha` true, and
// one without it with `alpha` false.
void TestASurfaceIsSentWithItsAlpha() {
  for (const bool alpha : {false, true}) {
    Window window;
    (void)window.Send();
    const Node surface = Add(window.model.Root(), Kind::kSurface);
    Expect(surface
               ->Edit([&](Properties &p) {
                 p.pixels = std::make_shared<const FakePixels>(9);
                 p.pixel_width = 1;
                 p.pixel_height = 1;
                 p.alpha = alpha;
               })
               .has_value());

    const auto out = window.Send();

    Expect(out.size() == 2);
    Expect(As<app::SetSurfaceOut>(out.at(1)).alpha == alpha);
  }
}

void TestASurfaceWithNoPixelsSendsOnlyItsAdd() {
  Window window;
  (void)window.Send();
  const Node surface = Add(window.model.Root(), Kind::kSurface);
  const auto out = window.Send();
  Expect(out.size() == 1);
  Expect(Is<app::NodeAdd>(out.at(0)));
}

void TestAChildInsertedBeforeASiblingNamesIt() {
  Window window;
  (void)window.Send();
  const Node last = Add(window.model.Root(), Kind::kBox);
  (void)window.Send();
  Node first = MakeNode(Kind::kBox);
  Expect(window.model.Root()
             .Adopt(*first, Placement{.before = last.get(), .row = 0})
             .has_value());

  Expect(window.model.Root().Children().at(0) == first.get());
  const auto out = window.Send();
  Expect(As<app::NodeAdd>(out.at(0)).node == first->Id());
  Expect(As<app::NodeAdd>(out.at(0)).before == last->Id());
}

void TestAddedSiblingsKeepTheirOrderWhateverIsAnnounced() {
  Window window;
  const Node old_one = Add(window.model.Root(), Kind::kBox);
  const Node old_two = Add(window.model.Root(), Kind::kBox);
  (void)window.Send();
  // Children now: [new_a, new_b, old_one, new_c, old_two, new_d].
  Node new_a = MakeNode(Kind::kBox);
  Node new_b = MakeNode(Kind::kBox);
  Node new_c = MakeNode(Kind::kBox);
  Node new_d = MakeNode(Kind::kBox);
  NodeState &root = window.model.Root();
  Expect(root.Adopt(*new_a, Placement{.before = old_one.get(), .row = 0})
             .has_value());
  Expect(root.Adopt(*new_b, Placement{.before = old_one.get(), .row = 0})
             .has_value());
  Expect(root.Adopt(*new_c, Placement{.before = old_two.get(), .row = 0})
             .has_value());
  Expect(root.Adopt(*new_d).has_value());

  const auto out = window.Send();
  Expect(CountOf<app::NodeAdd>(out) == 4);
  Expect(As<app::NodeAdd>(out.at(0)).node == new_a->Id());
  Expect(As<app::NodeAdd>(out.at(0)).before == old_one->Id());
  Expect(As<app::NodeAdd>(out.at(2)).node == new_b->Id());
  Expect(As<app::NodeAdd>(out.at(2)).before == old_one->Id());
  Expect(As<app::NodeAdd>(out.at(4)).node == new_c->Id());
  Expect(As<app::NodeAdd>(out.at(4)).before == old_two->Id());
  Expect(As<app::NodeAdd>(out.at(6)).node == new_d->Id());
  Expect(As<app::NodeAdd>(out.at(6)).before == 0);
}

void TestANewSiblingBeforeANewSiblingNamesTheNextAnnouncedOne() {
  Window window;
  const Node old_one = Add(window.model.Root(), Kind::kBox);
  (void)window.Send();
  Node middle = MakeNode(Kind::kBox);
  Node first = MakeNode(Kind::kBox);
  NodeState &root = window.model.Root();
  Expect(root.Adopt(*middle, Placement{.before = old_one.get(), .row = 0})
             .has_value());
  Expect(root.Adopt(*first, Placement{.before = middle.get(), .row = 0})
             .has_value());

  // Children now: [first, middle, old_one].
  const auto out = window.Send();
  Expect(As<app::NodeAdd>(out.at(0)).node == first->Id());
  Expect(As<app::NodeAdd>(out.at(0)).before == old_one->Id());
  Expect(As<app::NodeAdd>(out.at(2)).node == middle->Id());
  Expect(As<app::NodeAdd>(out.at(2)).before == old_one->Id());
}

void TestAListChildIsAddedAtItsRowWithNoBefore() {
  Window window;
  const Node list = Add(window.model.Root(), Kind::kList);
  Expect(list->Edit([](Properties &p) { p.rows = 100; }).has_value());
  (void)window.Send();
  Node row = MakeNode(Kind::kBox);
  Expect(
      list->Adopt(*row, Placement{.before = nullptr, .row = 42}).has_value());

  const auto out = window.Send();
  Expect(As<app::NodeAdd>(out.at(0)).row == 42);
  Expect(As<app::NodeAdd>(out.at(0)).before == 0);
  Expect(row->Row() == 42);
}

// A box under the root holding a box, both sent: the outer one and the inner
// one.
std::pair<Node, Node> AddAndSendNested(Window &window) {
  Node outer = Add(window.model.Root(), Kind::kBox);
  Node inner = Add(*outer, Kind::kBox);
  (void)window.Send();
  return {std::move(outer), std::move(inner)};
}

void TestARemovedNodeSendsOneRemoveForItsSubtree() {
  Window window;
  const auto [outer, inner] = AddAndSendNested(window);

  window.model.Root().Release(*outer);
  Expect(outer->Window() == nullptr);
  Expect(inner->Window() == nullptr);
  Expect(outer->Parent() == nullptr);
  Expect(window.model.Find(1) == nullptr);
  const auto out = window.Send();
  Expect(out.size() == 1);
  Expect(Is<app::NodeRemove>(out.at(0)));
  Expect(As<app::NodeRemove>(out.at(0)).node == 1);
  Expect(As<app::NodeRemove>(out.at(0)).window == 1);
}

void TestANodeAddedAndRemovedInOneTurnSendsNothing() {
  Window window;
  (void)window.Send();
  const Node box = Add(window.model.Root(), Kind::kBox);
  window.model.Root().Release(*box);

  Expect(window.Send().empty());
  Expect(window.model.NodeCount() == 1);
}

void TestARemoveComesBeforeTheAddsOfTheSameFlush() {
  Window window;
  const Node old_one = Add(window.model.Root(), Kind::kBox);
  (void)window.Send();
  window.model.Root().Release(*old_one);
  const Node new_one = Add(window.model.Root(), Kind::kBox);

  const auto out = window.Send();
  Expect(Is<app::NodeRemove>(out.at(0)));
  Expect(Is<app::NodeAdd>(out.at(1)));
  Expect(new_one->Id() != old_one->Id());
}

void TestAnIdIsReusedOnlyAfterItsRemovalWasSent() {
  Window window;
  Node one = Add(window.model.Root(), Kind::kBox);
  const Node two = Add(window.model.Root(), Kind::kBox);
  (void)window.Send();
  window.model.Root().Release(*one);

  // Removed in this turn, not yet sent: the id is still the worker's.
  const Node during = Add(window.model.Root(), Kind::kBox);
  Expect(during->Id() == 3);
  (void)window.Send();
  // Sent: the lowest free id is taken first.
  const Node after = Add(window.model.Root(), Kind::kBox);
  Expect(after->Id() == 1);
  const Node next = Add(window.model.Root(), Kind::kBox);
  Expect(next->Id() == 4);
}

void TestAnIdOfANodeTheWorkerNeverHeardOfIsReusedAtOnce() {
  Window window;
  (void)window.Send();
  Node one = Add(window.model.Root(), Kind::kBox);
  window.model.Root().Release(*one);
  const Node two = Add(window.model.Root(), Kind::kBox);

  Expect(two->Id() == 1);
  const auto out = window.Send();
  Expect(CountOf<app::NodeRemove>(out) == 0);
  Expect(As<app::NodeAdd>(out.at(0)).node == 1);
}

void TestAllIdsOfARemovedSubtreeAreFreedAfterTheFlush() {
  Window window;
  const auto [outer, inner] = AddAndSendNested(window);
  window.model.Root().Release(*outer);
  (void)window.Send();

  const Node a = Add(window.model.Root(), Kind::kBox);
  const Node b = Add(window.model.Root(), Kind::kBox);
  const Node c = Add(window.model.Root(), Kind::kBox);
  Expect(a->Id() == 1);
  Expect(b->Id() == 2);
  Expect(c->Id() == 3);
}

void TestARemovedNodeCanJoinAgainWithAFreshId() {
  Window window;
  Node box = Add(window.model.Root(), Kind::kBox);
  (void)window.Send();
  window.model.Root().Release(*box);
  (void)window.Send();
  Expect(window.model.Root().Adopt(*box).has_value());

  Expect(box->Id() == 1);
  const auto out = window.Send();
  Expect(Is<app::NodeAdd>(out.at(0)));
}

void TestTheLiveIdsStayBoundedWhileWidgetsComeAndGo() {
  Window window;
  (void)window.Send();
  for (int round = 0; round < 50; ++round) {
    const Node box = Add(window.model.Root(), Kind::kBox);
    Expect(box->Id() <= 2);
    window.model.Root().Release(*box);
    (void)window.Send();
  }
}

void TestAReplayGivesTheWholeWindowAtItsLatestSize() {
  Window window;
  const Node outer = Add(window.model.Root(), Kind::kBox);
  const Node first = Add(*outer, Kind::kText);
  const Node second = Add(*outer, Kind::kButton);
  (void)window.Send();
  window.model.SetSize(Size{.width = 640, .height = 480});
  Node middle = MakeNode(Kind::kBox);
  Expect(outer->Adopt(*middle, Placement{.before = second.get(), .row = 0})
             .has_value());
  (void)window.Send();

  const auto out = window.model.Replay();
  Expect(Is<app::CreateWindow>(out.at(0)));
  Expect(As<app::CreateWindow>(out.at(0)).width == 640);
  Expect(As<app::CreateWindow>(out.at(0)).height == 480);
  Expect(As<app::CreateWindow>(out.at(0)).min_width == 200);
  Expect(Is<app::SetBox>(out.at(1)));
  // The children of `outer` in their order, each added last.
  Expect(CountOf<app::NodeAdd>(out) == 4);
  std::vector<std::uint32_t> order;
  for (const auto &message : out) {
    if (Is<app::NodeAdd>(message)) {
      Expect(As<app::NodeAdd>(message).before == 0);
      order.push_back(As<app::NodeAdd>(message).node);
    }
  }
  const std::vector<std::uint32_t> wanted{outer->Id(), first->Id(),
                                          middle->Id(), second->Id()};
  Expect(order == wanted);
  Expect(!window.model.Dirty());
}

// Covers: file-tracking R39: the app's set of a sent field's text goes out as
// the field's whole text with its caret and anchor at its end, once, after the
// field's set; a field not yet sent, an edit the worker made and a set that
// leaves the text as it is send none.
void TestASetFieldTextGoesOutWithTheCaretAtItsEnd() {
  Window window;
  const Node field = Add(window.model.Root(), Kind::kField);
  Expect(field->Edit([](Properties &p) { p.text = "one"; }).has_value());
  Expect(field->Model() != nullptr && field->Model()->text == "one");
  Expect(CountOf<app::SetFieldText>(window.Send()) == 0);

  Expect(edit::SetFieldText(*field, "héllo").has_value());
  Expect(field->Model()->text == "héllo" && field->Model()->caret == 6);
  const auto out = window.Send();
  Expect(out.size() == 2 && Is<app::SetField>(out.at(0)));
  Expect(CountOf<app::SetFieldText>(out) == 1);
  for (const auto &message : out) {
    if (Is<app::SetFieldText>(message)) {
      const auto &text = As<app::SetFieldText>(message);
      Expect(text.node == field->Id() && text.text == "héllo");
      Expect(text.caret == 6 && text.anchor == 6);
    }
  }
  Expect(window.Send().empty());

  // The toolkit's own text input changes the model; the record follows it.
  field->Model()->text = "héllo!";
  Expect(field->FollowModel());
  (void)window.Send();
  Expect(field->Props().text == "héllo!");
  Expect(edit::SetFieldText(*field, "héllo!").has_value());
  Expect(CountOf<app::SetFieldText>(window.Send()) == 0);
}

void TestAReplaySendsEachFieldsLatestText() {
  Window window;
  const Node field = Add(window.model.Root(), Kind::kField);
  Expect(field->Edit([](Properties &p) { p.text = "hello"; }).has_value());
  field->Model()->text = "hello!";
  Expect(field->FollowModel());
  (void)window.Send();

  const auto out = window.model.Replay();
  Expect(CountOf<app::SetField>(out) == 1);
  Expect(As<app::SetField>(out.at(3)).text == "hello!");
}

void TestAReplayOfANodeNotYetSentGivesItWhole() {
  Window window;
  const Node box = Add(window.model.Root(), Kind::kBox);

  const auto out = window.model.Replay();
  Expect(CountOf<app::NodeAdd>(out) == 1);
  Expect(window.Send().empty());
  Expect(box->Id() == 1);
}

void TestAReplayBringsNoRemoveOfWhatTheOldWorkerHeld() {
  Window window;
  const Node box = Add(window.model.Root(), Kind::kBox);
  (void)window.Send();
  window.model.Root().Release(*box);

  const auto out = window.model.Replay();
  Expect(CountOf<app::NodeRemove>(out) == 0);
  Expect(CountOf<app::NodeAdd>(out) == 0);
  // The id the old worker held is free for the new one.
  const Node again = Add(window.model.Root(), Kind::kBox);
  Expect(again->Id() == 1);
}

void TestASubtreeBuiltOutsideJoinsWithItsIdsInOrder() {
  Window window;
  (void)window.Send();
  Node outer = MakeNode(Kind::kBox);
  Node inner = MakeNode(Kind::kBox);
  Node leaf = MakeNode(Kind::kText);
  Expect(outer->Adopt(*inner).has_value());
  Expect(inner->Adopt(*leaf).has_value());
  Expect(outer->Window() == nullptr);
  Expect(outer->Id() == 0);

  Expect(window.model.Root().Adopt(*outer).has_value());
  Expect(outer->Id() == 1);
  Expect(inner->Id() == 2);
  Expect(leaf->Id() == 3);
  Expect(window.model.NodeCount() == 4);
  Expect(CountOf<app::NodeAdd>(window.Send()) == 3);
}

void TestADestroyedNodeLeavesItsWindow() {
  Window window;
  (void)window.Send();
  {
    const Node box = Add(window.model.Root(), Kind::kBox);
    const Node child = Add(*box, Kind::kBox);
    (void)window.Send();
    Expect(window.model.NodeCount() == 3);
  }

  Expect(window.model.NodeCount() == 1);
  Expect(window.model.Root().Children().empty());
  // The child went first, then the box: a remove for each.
  const auto out = window.Send();
  Expect(out.size() == 2);
  Expect(As<app::NodeRemove>(out.at(0)).node == 2);
  Expect(As<app::NodeRemove>(out.at(1)).node == 1);
}

void TestADestroyedModelLeavesItsNodesFree() {
  Node box = MakeNode(Kind::kBox);
  {
    Window window;
    Expect(window.model.Root().Adopt(*box).has_value());
    Expect(box->Window() != nullptr);
  }

  Expect(box->Window() == nullptr);
  Expect(box->Id() == 0);
}

void TestATreeOutsideAWindowTakesChildrenAndEditsToo() {
  Node outer = MakeNode(Kind::kBox);
  Node inner = MakeNode(Kind::kText);
  Expect(outer->Adopt(*inner).has_value());
  Expect(inner->Parent() == outer.get());
  Expect(outer->Edit([](Properties &p) { p.gap = "4"; }).has_value());

  outer->Release(*inner);
  Expect(inner->Parent() == nullptr);
  Expect(outer->Children().empty());
}

void TestAChildUnderAParentThatHoldsNothingIsRefused() {
  Node text = MakeNode(Kind::kText);
  Node child = MakeNode(Kind::kBox);
  Expect(Refused(text->Adopt(*child), Error::kParentHoldsNothing));
  Expect(child->Parent() == nullptr);
  Expect(text->Children().empty());
  for (const Kind kind : {Kind::kField, Kind::kSurface, Kind::kRegion}) {
    Node leaf = MakeNode(kind);
    Expect(Refused(leaf->Adopt(*child), Error::kParentHoldsNothing));
  }
}

void TestAControlUnderAButtonIsRefused() {
  Node button = MakeNode(Kind::kButton);
  Node field = MakeNode(Kind::kField);
  Node list = MakeNode(Kind::kList);
  Node other = MakeNode(Kind::kButton);
  Node text = MakeNode(Kind::kText);
  Expect(Refused(button->Adopt(*field), Error::kControlUnderButton));
  Expect(Refused(button->Adopt(*list), Error::kControlUnderButton));
  Expect(Refused(button->Adopt(*other), Error::kControlUnderButton));
  Expect(button->Adopt(*text).has_value());
}

// A box that takes presses of the left button.
Node PointerBox() {
  Node box = MakeNode(Kind::kBox);
  Expect(TakePresses(*box).has_value());
  return box;
}

// Covers: canvas-slider R11, R19
void TestABoxThatTakesPressesIsRefusedUnderAButtonHoweverDeep() {
  const Node button = MakeNode(Kind::kButton);
  const Node child = PointerBox();
  Expect(Refused(button->Adopt(*child), Error::kControlUnderButton));

  // In a subtree that joins a button.
  const Node holder = MakeNode(Kind::kBox);
  const Node inner = PointerBox();
  Expect(holder->Adopt(*inner).has_value());
  Expect(Refused(button->Adopt(*holder), Error::kControlUnderButton));

  // In a box that is already under one.
  const Node plain = Add(*button, Kind::kBox);
  const Node late = PointerBox();
  Expect(Refused(plain->Adopt(*late), Error::kControlUnderButton));
  Expect(plain->Children().empty());
}

// Covers: canvas-slider R11: a box that only takes the focus is a control, so
// it is under no button either, as the worker rules.
void TestABoxThatTakesTheFocusIsRefusedUnderAButton() {
  const Node button = MakeNode(Kind::kButton);
  const Node box = MakeNode(Kind::kBox);
  Expect(TakeFocus(*box).has_value());
  Expect(Refused(button->Adopt(*box), Error::kControlUnderButton));
}

void TestAScrollHoldsOneChild() {
  Node scroll = MakeNode(Kind::kScroll);
  Node one = MakeNode(Kind::kBox);
  Node two = MakeNode(Kind::kBox);
  Expect(scroll->Adopt(*one).has_value());
  Expect(Refused(scroll->Adopt(*two), Error::kScrollHoldsOne));
  scroll->Release(*one);
  Expect(scroll->Adopt(*two).has_value());
}

void TestAListRowMustBeBelowTheRowsAndNotHeld() {
  Node list = MakeNode(Kind::kList);
  Expect(list->Edit([](Properties &p) { p.rows = 10; }).has_value());
  Node held = MakeNode(Kind::kBox);
  Node same = MakeNode(Kind::kBox);
  Node past = MakeNode(Kind::kBox);
  Node last = MakeNode(Kind::kBox);
  Expect(
      list->Adopt(*held, Placement{.before = nullptr, .row = 3}).has_value());
  Expect(Refused(list->Adopt(*same, Placement{.before = nullptr, .row = 3}),
                 Error::kRowHeld));
  Expect(Refused(list->Adopt(*past, Placement{.before = nullptr, .row = 10}),
                 Error::kRowOutOfRange));
  Expect(
      list->Adopt(*last, Placement{.before = nullptr, .row = 9}).has_value());
}

void TestARowCountBelowAHeldRowIsRefused() {
  Node list = MakeNode(Kind::kList);
  Expect(list->Edit([](Properties &p) { p.rows = 10; }).has_value());
  Node held = MakeNode(Kind::kBox);
  Expect(
      list->Adopt(*held, Placement{.before = nullptr, .row = 7}).has_value());

  Expect(Refused(list->Edit([](Properties &p) { p.rows = 7; }),
                 Error::kRowsBelowChild));
  Expect(list->Props().rows == 10);
  Expect(list->Edit([](Properties &p) { p.rows = 8; }).has_value());
}

void TestABeforeThatIsNotAChildOfTheParentIsRefused() {
  Node outer = MakeNode(Kind::kBox);
  Node other = MakeNode(Kind::kBox);
  Node stray = MakeNode(Kind::kBox);
  Node child = MakeNode(Kind::kBox);
  Expect(other->Adopt(*stray).has_value());
  Expect(
      Refused(outer->Adopt(*child, Placement{.before = stray.get(), .row = 0}),
              Error::kBeforeNotAChild));
  Expect(child->Parent() == nullptr);
}

void TestABeforeUnderAListIsRefused() {
  Node list = MakeNode(Kind::kList);
  Expect(list->Edit([](Properties &p) { p.rows = 10; }).has_value());
  Node held = MakeNode(Kind::kBox);
  Node child = MakeNode(Kind::kBox);
  Expect(
      list->Adopt(*held, Placement{.before = nullptr, .row = 1}).has_value());
  Expect(Refused(list->Adopt(*child, Placement{.before = held.get(), .row = 2}),
                 Error::kBeforeUnderList));
}

void TestAMaximumBelowItsMinimumIsRefusedAndChangesNothing() {
  Window window;
  const Node box = Add(window.model.Root(), Kind::kBox);
  (void)window.Send();

  Expect(Refused(box->Edit([](Properties &p) {
    p.item.min_width = 100;
    p.item.max_width = 50;
  }),
                 Error::kMaximumBelowMinimum));
  Expect(Refused(box->Edit([](Properties &p) {
    p.item.min_height = 100;
    p.item.max_height = 99;
  }),
                 Error::kMaximumBelowMinimum));
  Expect(box->Props().item.min_width == 0);
  Expect(!window.model.Dirty());
  Expect(window.Send().empty());
  Expect(box->Edit([](Properties &p) {
              p.item.min_width = 100;
              p.item.max_width = 100;
            })
             .has_value());
}

void TestAFieldsTextAndMaxLengthAreHeldToEachOther() {
  Node field = MakeNode(Kind::kField);
  Expect(field
             ->Edit([](Properties &p) {
               p.max_length = 3;
               p.text = "abc";
             })
             .has_value());
  Expect(Refused(field->Edit([](Properties &p) { p.text = "abcd"; }),
                 Error::kFieldTextTooLong));
  Expect(Refused(field->Edit([](Properties &p) { p.max_length = 2; }),
                 Error::kFieldTextTooLong));
  Expect(field->Props().text == "abc" && field->Props().max_length == 3);
  // Code points, not bytes.
  Expect(field->Edit([](Properties &p) { p.text = "\xC3\xA9\xC3\xA9\xC3\xA9"; })
             .has_value());
}

void TestAFieldsTextIsAtMost1024Bytes() {
  Node field = MakeNode(Kind::kField);
  Expect(field->Edit([](Properties &p) { p.text = std::string(1024, 'x'); })
             .has_value());
  Expect(Refused(
      field->Edit([](Properties &p) { p.text = std::string(1025, 'x'); }),
      Error::kFieldTextTooLong));
  Expect(Refused(
      field->Edit([](Properties &p) { p.placeholder = std::string(257, 'x'); }),
      Error::kTextTooLong));
}

void TestATextIsAtMost4096Bytes() {
  Node text = MakeNode(Kind::kText);
  Expect(text->Edit([](Properties &p) { p.text = std::string(4096, 'x'); })
             .has_value());
  Expect(Refused(
      text->Edit([](Properties &p) { p.text = std::string(4097, 'x'); }),
      Error::kTextTooLong));
  Expect(text->Props().text.size() == 4096);
}

void TestARoleMustBeAnAccessibilityRole() {
  Node box = MakeNode(Kind::kBox);
  Expect(box->Edit([](Properties &p) { p.item.role = "group"; }).has_value());
  Expect(Refused(box->Edit([](Properties &p) { p.item.role = "banner"; }),
                 Error::kUnknownRole));
  Expect(box->Props().item.role == "group");
}

// 64 texts of 4,096 bytes under the root: the 256 KiB a window holds.
std::vector<Node> FillWithText(Window &window) {
  std::vector<Node> texts;
  for (int index = 0; index < 64; ++index) {
    texts.push_back(Add(window.model.Root(), Kind::kText));
    Expect(texts.back()
               ->Edit([](Properties &p) { p.text = std::string(4096, 'x'); })
               .has_value());
  }
  return texts;
}

void TestAWindowHoldsOnly256KiBOfText() {
  Window window;
  const std::vector<Node> texts = FillWithText(window);
  Expect(window.model.Counts().text_bytes == std::size_t{64} * 4096);
  Node more = Add(window.model.Root(), Kind::kText);
  Expect(
      Refused(more->Edit([](Properties &p) { p.text = std::string(1, 'x'); }),
              Error::kWindowTextTooLong));
  // Text goes when its node does.
  window.model.Root().Release(*texts.back());
  Expect(window.model.Counts().text_bytes == std::size_t{63} * 4096);
  Expect(more->Edit([](Properties &p) { p.text = std::string(4096, 'x'); })
             .has_value());
}

void TestASubtreeJoiningAFullWindowIsRefusedWhole() {
  Window window;
  const std::vector<Node> texts = FillWithText(window);
  Node outer = MakeNode(Kind::kBox);
  Node text = MakeNode(Kind::kText);
  Expect(text->Edit([](Properties &p) { p.text = "x"; }).has_value());
  Expect(outer->Adopt(*text).has_value());

  Expect(Refused(window.model.Root().Adopt(*outer), Error::kWindowTextTooLong));
  Expect(outer->Window() == nullptr);
  Expect(text->Window() == nullptr);
  Expect(window.model.NodeCount() == 65);
}

void TestAWindowHolds4096Nodes() {
  Window window;
  std::vector<Node> boxes;
  // A flush every 1,000 nodes keeps each turn within the change limit.
  while (window.model.NodeCount() < 4096) {
    boxes.push_back(MakeNode(Kind::kBox));
    Expect(window.model.Root().Adopt(*boxes.back()).has_value());
    if (boxes.size() % 1000 == 0) {
      (void)window.Send();
    }
  }
  Node one_more = MakeNode(Kind::kBox);
  Expect(Refused(window.model.Root().Adopt(*one_more), Error::kTooManyNodes));
  Expect(one_more->Window() == nullptr);
  Expect(window.model.NodeCount() == 4096);
}

// A chain of `levels` boxes, each in the one before and the first under the
// root, kept in `chain`; the last of them.
NodeState *ChainDownTo(Window &window, std::vector<Node> &chain, int levels) {
  NodeState *parent = &window.model.Root();
  for (int level = 0; level < levels; ++level) {
    chain.push_back(MakeNode(Kind::kBox));
    Expect(parent->Adopt(*chain.back()).has_value());
    parent = chain.back().get();
  }
  return parent;
}

void TestANodeBelow32LevelsIsRefused() {
  Window window;
  std::vector<Node> chain;
  NodeState *parent = ChainDownTo(window, chain, 32);
  Node deeper = MakeNode(Kind::kBox);
  Expect(Refused(parent->Adopt(*deeper), Error::kTooDeep));
  Expect(deeper->Window() == nullptr);
}

void TestASubtreeThatWouldGoTooDeepIsRefusedWhole() {
  Window window;
  std::vector<Node> chain;
  NodeState *parent = ChainDownTo(window, chain, 30);
  Node top = MakeNode(Kind::kBox);
  Node middle = MakeNode(Kind::kBox);
  Node bottom = MakeNode(Kind::kBox);
  Expect(top->Adopt(*middle).has_value());
  Expect(middle->Adopt(*bottom).has_value());

  Expect(Refused(parent->Adopt(*top), Error::kTooDeep));
  Expect(top->Window() == nullptr);
  Expect(bottom->Window() == nullptr);
  Expect(window.model.NodeCount() == 31);
}

void TestMoreThan4096ChangesInOneTurnAreRefused() {
  Window window;
  std::vector<Node> boxes;
  Error refused = Error::kNotConnected;
  // Each node is two changes, its add and its set, and the window two more.
  for (int index = 0; index < 2100; ++index) {
    boxes.push_back(MakeNode(Kind::kBox));
    const auto joined = window.model.Root().Adopt(*boxes.back());
    if (!joined) {
      refused = joined.error();
      break;
    }
  }
  Expect(refused == Error::kTooManyChanges);
  Expect(boxes.size() == 2048);
  Expect(boxes.back()->Window() == nullptr);
  Expect(window.Send().size() == 4096);
  // A new turn has room again.
  Expect(window.model.Root().Adopt(*boxes.back()).has_value());
}

// A node that leaves before it was sent sends nothing, so it takes none of
// the turn's 4,096 changes: a list of rows rebuilt many times in one turn
// counts once.
void TestANodeThatLeavesUnsentNoLongerCounts() {
  Window window;
  const Node box = MakeNode(Kind::kBox);
  for (int time = 0; time < 3000; ++time) {
    if (!window.model.Root().Adopt(*box).has_value()) {
      Expect(false, "refused at " + std::to_string(time));
      return;
    }
    window.model.Root().Release(*box);
  }
  Expect(window.pending.Count() == 2);
}

// A transition of the fill over `duration`.
app::SetTransition FillTransition(const std::string &duration) {
  app::SetTransition transition;
  transition.property = app::Property::kFill;
  transition.duration = duration;
  return transition;
}

// All a node counted before it was sent goes with it: its motions and its
// area's text too, so rebuilding them many times in a turn counts nothing.
void TestANodeThatLeavesUnsentTakesAllItCounted() {
  Window window;
  const Node box = MakeNode(Kind::kBox);
  Expect(box->AddMotion(FillTransition("100")).has_value());
  const Node area = MakeNode(Kind::kTextArea);
  Expect(window.model.Root().Adopt(*box).has_value());
  Expect(window.model.Root().Adopt(*area).has_value());
  area->AreaSetQueued();
  window.model.Root().Release(*box);
  window.model.Root().Release(*area);
  Expect(window.pending.Count() == 2);
}

// A node the worker was told of sends nothing but its removal once it leaves,
// so what the turn counted for it before that goes with it.
void TestASentNodeThatLeavesCountsOnlyItsRemoval() {
  Window window;
  const Node area = Add(window.model.Root(), Kind::kTextArea);
  (void)window.Send();
  area->AreaSetQueued();
  window.model.Root().Release(*area);
  Expect(window.pending.Count() == 1, "an area's set");

  window.pending.Reset();
  const Node box = Add(window.model.Root(), Kind::kBox);
  (void)window.Send();
  Expect(box->Edit([](Properties &p) { p.gap = "4"; }).has_value());
  window.model.Root().Release(*box);
  Expect(window.pending.Count() == 1, "a record");

  window.pending.Reset();
  const Node moving = Add(window.model.Root(), Kind::kBox);
  (void)window.Send();
  Expect(moving->AddMotion(FillTransition("100")).has_value());
  window.model.Root().Release(*moving);
  Expect(window.pending.Count() == 1, "a motion");

  window.pending.Reset();
  const Node field = Add(window.model.Root(), Kind::kField);
  (void)window.Send();
  Expect(edit::SetFieldText(*field, "typed").has_value());
  window.model.Root().Release(*field);
  Expect(window.pending.Count() == 1, "a field's text");

  window.pending.Reset();
  const Node edited = Add(window.model.Root(), Kind::kTextArea);
  (void)window.Send();
  edited->QueueAreaOut(AreaChange(5, "xyz"));
  window.model.Root().Release(*edited);
  Expect(window.pending.Count() == 1, "an area's edit");
}

// A transaction that went without a node, as a closing window's does, already
// stopped counting it: the node then takes nothing from the next one's count.
void TestANodeLeftOutOfASentTransactionTakesNothingBack() {
  Window window;
  const Node box = Add(window.model.Root(), Kind::kBox);
  window.pending.Reset();
  window.pending.Add(5);
  window.model.Root().Release(*box);
  Expect(window.pending.Count() == 5);
}

void TestAnEditOfASentNodeCountsAsOneChange() {
  Window window;
  const Node box = Add(window.model.Root(), Kind::kBox);
  (void)window.Send();
  // 4,095 more changes fit in the turn; the edits of one node are one.
  for (int index = 0; index < 5000; ++index) {
    Expect(box->Edit([&](Properties &p) { p.gap = std::to_string(index % 9); })
               .has_value());
  }
  Expect(window.pending.Count() == 1);
}

void TestAMotionCountsAsOneChangeEach() {
  Window window;
  const Node box = Add(window.model.Root(), Kind::kBox);
  (void)window.Send();

  app::SetTransition transition = FillTransition("100");
  Expect(box->AddMotion(transition).has_value());
  Expect(window.pending.Count() == 1);
}

void TestTheModelCountsMotionsAndRefusesThe257th() {
  Window window;
  const Node box = Add(window.model.Root(), Kind::kBox);
  Expect(window.model.Counts().motions == 0);
  app::Animate animate;
  animate.property = app::Property::kOpacity;
  animate.from = "0";
  animate.to = "255";
  animate.duration = "100";
  animate.repeat = 1;
  Expect(box->AddMotion(animate).has_value());
  Expect(window.model.Counts().motions == 1);
  // The same property again replaces the animation: still one.
  Expect(box->AddMotion(animate).has_value());
  Expect(window.model.Counts().motions == 1);

  std::vector<Node> others;
  while (window.model.Counts().motions < 256) {
    others.push_back(Add(window.model.Root(), Kind::kBox));
    Expect(others.back()->AddMotion(animate).has_value());
    (void)window.Send();
  }
  Node over = Add(window.model.Root(), Kind::kBox);
  Expect(Refused(over->AddMotion(animate), Error::kTooManyMotions));
  Expect(window.model.Counts().motions == 256);
  // A stop makes room.
  app::StopAnimation stop;
  stop.property = app::Property::kOpacity;
  Expect(others.back()->AddMotion(stop).has_value());
  Expect(window.model.Counts().motions == 255);
  Expect(over->AddMotion(animate).has_value());
}

void TestMotionsAreSentOnceAndReplayedAsTheyStand() {
  Window window;
  const Node box = Add(window.model.Root(), Kind::kBox);
  (void)window.Send();
  app::SetTransition transition = FillTransition("motion.fade");
  transition.easing = app::Easing::kEaseOut;
  app::Animate animate;
  animate.property = app::Property::kOffset;
  animate.from = "0% 0";
  animate.to = "70% 0";
  animate.duration = "motion.progress";
  animate.easing = app::Easing::kEaseInOut;
  animate.alternate = true;
  Expect(box->AddMotion(transition).has_value());
  Expect(box->AddMotion(animate).has_value());

  const auto out = window.Send();
  Expect(out.size() == 2);
  Expect(As<app::SetTransition>(out.at(0)).node == box->Id());
  Expect(As<app::SetTransition>(out.at(0)).window == 1);
  Expect(As<app::Animate>(out.at(1)).node == box->Id());
  Expect(As<app::Animate>(out.at(1)).to == "70% 0");

  const auto replay = window.model.Replay();
  Expect(CountOf<app::SetTransition>(replay) == 1);
  Expect(CountOf<app::Animate>(replay) == 1);
  Expect(window.Send().empty());
}

void TestATransitionOfDurationZeroRemovesItAndAStopRemovesAnAnimation() {
  Window window;
  const Node box = Add(window.model.Root(), Kind::kBox);
  app::SetTransition transition = FillTransition("100");
  app::Animate animate;
  animate.property = app::Property::kFill;
  animate.from = "#000";
  animate.to = "#fff";
  animate.duration = "100";
  Expect(box->AddMotion(transition).has_value());
  Expect(box->AddMotion(animate).has_value());
  Expect(window.model.Counts().motions == 2);
  (void)window.Send();

  transition.duration = "0";
  app::StopAnimation stop;
  stop.property = app::Property::kFill;
  Expect(box->AddMotion(transition).has_value());
  Expect(box->AddMotion(stop).has_value());
  Expect(window.model.Counts().motions == 0);
  const auto out = window.Send();
  Expect(CountOf<app::SetTransition>(out) == 1);
  Expect(CountOf<app::StopAnimation>(out) == 1);
  Expect(CountOf<app::Animate>(window.model.Replay()) == 0);
}

void TestAMotionSentBeforeTheNodeJoinsIsSentWithItsAdd() {
  Window window;
  (void)window.Send();
  Node box = MakeNode(Kind::kBox);
  app::Animate animate;
  animate.property = app::Property::kOpacity;
  animate.from = "0";
  animate.to = "255";
  animate.duration = "100";
  Expect(box->AddMotion(animate).has_value());
  Expect(window.model.Root().Adopt(*box).has_value());
  Expect(window.model.Counts().motions == 1);

  const auto out = window.Send();
  Expect(Is<app::NodeAdd>(out.at(0)));
  Expect(Is<app::SetBox>(out.at(1)));
  Expect(Is<app::Animate>(out.at(2)));
  Expect(out.size() == 3);
}

// Covers: desktop R53, Limits: the windows of a connection hold 64 Mi device
// pixels in all, the new one counted at the scale.
void TestTheDevicePixelsOfAllTheWindowsAreCheckedBeforeAWindowIsMade() {
  constexpr std::int64_t kBudget = 67108864;
  constexpr std::int64_t kSpec = std::int64_t{400} * 300;
  Expect(WindowModel::CheckWindow(TitledSpec(), 1, 0, kBudget - kSpec)
             .has_value());
  Expect(
      Refused(WindowModel::CheckWindow(TitledSpec(), 1, 0, kBudget - kSpec + 1),
              Error::kTooManyDevicePixels));
  Expect(
      Refused(WindowModel::CheckWindow(TitledSpec(), 1, 0, kBudget - kSpec, 2),
              Error::kTooManyDevicePixels));
  Expect(WindowModel::CheckWindow(TitledSpec(), 1, 0, kBudget - (4 * kSpec), 2)
             .has_value());
}

void TestWindowRulesAreCheckedBeforeAWindowIsMade() {
  Expect(WindowModel::CheckWindow(TitledSpec(), 0).has_value());
  Expect(Refused(WindowModel::CheckWindow(TitledSpec(), 256),
                 Error::kTooManyWindows));
  WindowSpec wide = TitledSpec();
  wide.size = {.width = 4097, .height = 300};
  Expect(Refused(WindowModel::CheckWindow(wide, 0), Error::kWindowTooWide));
  wide.size = {.width = 400, .height = 4097};
  Expect(Refused(WindowModel::CheckWindow(wide, 0), Error::kWindowTooWide));
  // The side limit itself is allowed, in each direction.
  wide.size = {.width = 4096, .height = 300};
  Expect(WindowModel::CheckWindow(wide, 0).has_value());
  wide.size = {.width = 400, .height = 4096};
  Expect(WindowModel::CheckWindow(wide, 0).has_value());
  WindowSpec small = TitledSpec();
  small.minimum = {.width = 63, .height = 100};
  Expect(
      Refused(WindowModel::CheckWindow(small, 0), Error::kMinimumOutOfRange));
  small.minimum = {.width = 401, .height = 100};
  Expect(
      Refused(WindowModel::CheckWindow(small, 0), Error::kMinimumOutOfRange));
  WindowSpec titled = TitledSpec();
  titled.title = "";
  Expect(Refused(WindowModel::CheckWindow(titled, 0), Error::kOutOfRange));
  titled.title = std::string(129, 'x');
  Expect(Refused(WindowModel::CheckWindow(titled, 0), Error::kOutOfRange));
  titled.title = std::string(128, 'x');
  Expect(WindowModel::CheckWindow(titled, 0).has_value());
}

// A desktop window of the kind, as the desktop makes it.
WindowSpec Desktop(WindowKind kind, Size size) {
  WindowSpec spec{.title = "Desktop",
                  .size = size,
                  .minimum = {.width = 64, .height = 64},
                  .resizable = false};
  spec.kind = kind;
  return spec;
}

// Covers: desktop R34, R35: a bar or a dock has the floor of its kind
// and no minimum of its own, and the desktop has one of each and three menus.
void TestADesktopWindowHasItsKindsFloorAndLimit() {
  const auto bar = Desktop(WindowKind::kBar, {.width = 1280, .height = 28});
  Expect(WindowModel::CheckWindow(bar, 0, 0).has_value());
  Expect(Refused(WindowModel::CheckWindow(bar, 0, 1),
                 Error::kTooManyDesktopWindows));
  Expect(
      Refused(WindowModel::CheckWindow(bar, 256, 0), Error::kTooManyWindows));
  Expect(WindowModel::CheckWindow(
             Desktop(WindowKind::kDock, {.width = 1, .height = 1}), 0, 0)
             .has_value());
  Expect(
      Refused(WindowModel::CheckWindow(
                  Desktop(WindowKind::kDock, {.width = 1, .height = 0}), 0, 0),
              Error::kWindowTooSmall));
  Expect(
      Refused(WindowModel::CheckWindow(
                  Desktop(WindowKind::kBar, {.width = 0, .height = 28}), 0, 0),
              Error::kWindowTooSmall));
  Expect(Refused(
      WindowModel::CheckWindow(
          Desktop(WindowKind::kBar, {.width = 4097, .height = 28}), 0, 0),
      Error::kWindowTooWide));
  WindowSpec untitled = bar;
  untitled.title = "";
  Expect(Refused(WindowModel::CheckWindow(untitled, 0, 0), Error::kOutOfRange));
}

// Covers: desktop R35: a menu window is fitted, so it has no size, and
// the desktop has three: a menu, its submenu and a menu of the dock's own.
void TestAMenuWindowIsFittedAndTheDesktopHasThree() {
  WindowSpec menu = Desktop(WindowKind::kMenu, {.width = 0, .height = 0});
  menu.anchor = 3;
  Expect(WindowModel::CheckWindow(menu, 0, 0).has_value());
  Expect(WindowModel::CheckWindow(menu, 2, 2).has_value());
  Expect(Refused(WindowModel::CheckWindow(menu, 3, 3),
                 Error::kTooManyDesktopWindows));
}

// Covers: desktop R35: a bar or a dock is placed on the screen.
void TestADesktopWindowsPlaceIsWithinTheScreensBounds() {
  WindowSpec bar = Desktop(WindowKind::kBar, {.width = 1280, .height = 28});
  bar.at = {.x = 8192, .y = 8192};
  Expect(WindowModel::CheckWindow(bar, 0, 0).has_value());
  bar.at = {.x = 8193, .y = 0};
  Expect(Refused(WindowModel::CheckWindow(bar, 0, 0), Error::kOutOfRange));
  bar.at = {.x = 0, .y = 8193};
  Expect(Refused(WindowModel::CheckWindow(bar, 0, 0), Error::kOutOfRange));
  bar.at = {.x = -1, .y = 0};
  Expect(Refused(WindowModel::CheckWindow(bar, 0, 0), Error::kOutOfRange));
}

// Covers: desktop R35: the creation carries the kind, the place and the
// anchor, the first time and in a replay.
void TestTheCreationCarriesTheKindThePlaceAndTheAnchor() {
  PendingChanges pending;
  FakeWindowEvents events;
  WindowSpec spec = Desktop(WindowKind::kMenu, {.width = 0, .height = 0});
  spec.at = {.x = 30, .y = 40};
  spec.anchor = 5;
  WindowModel model{2, spec, &events, pending};
  Expect(model.Kind() == WindowKind::kMenu);

  const auto flushed = model.Flush();
  Expect(!flushed.empty() && Is<app::CreateWindow>(flushed.at(0)));
  const auto replayed = model.Replay();
  Expect(!replayed.empty() && Is<app::CreateWindow>(replayed.at(0)));
  for (const auto &out : {flushed, replayed}) {
    if (out.empty() || !Is<app::CreateWindow>(out.at(0))) {
      continue;
    }
    const auto &create = As<app::CreateWindow>(out.at(0));
    Expect(create.kind == app::WindowKind::kMenu);
    Expect(create.x == 30 && create.y == 40);
    Expect(create.anchor == 5);
    Expect(create.width == 0 && create.height == 0);
  }
}

// Covers: file-tracking R42: a menu window's list follows its creation as
// batches and an end, in a first flush and in a replay, the creation naming
// the count.
void TestAMenuWindowsListFollowsItsCreationInBatches() {
  PendingChanges pending;
  FakeWindowEvents events;
  WindowSpec spec = Desktop(WindowKind::kMenu, {.width = 0, .height = 0});
  spec.items = {{.item = 1,
                 .title = "Open",
                 .enabled = true,
                 .shortcut = "",
                 .checkable = false,
                 .checked = false,
                 .submenu = false},
                {.item = 0,
                 .title = "",
                 .enabled = true,
                 .shortcut = "",
                 .checkable = false,
                 .checked = false,
                 .submenu = false}};
  WindowModel model{7, spec, &events, pending};

  const auto flushed = model.Flush();
  const auto replayed = model.Replay();

  for (const auto &out : {flushed, replayed}) {
    Expect(out.size() >= 3);
    const auto &create = As<app::CreateWindow>(out.at(0));
    Expect(create.count == 2);
    const auto &batch = As<app::MenuItems>(out.at(1));
    Expect(batch.kind == 1 && batch.target == 7 && batch.count == 2);
    Expect(batch.items.size() == 2 && batch.items.at(0).title == "Open");
    Expect(As<app::MenuItemsEnd>(out.at(2)).target == 7);
  }
}

// Covers: desktop R35: a normal window is `normal`, at no place, anchored to
// nothing.
void TestANormalWindowIsSentAsNormalWithNoAnchor() {
  Window window;
  const auto out = window.Send();
  const auto &create = As<app::CreateWindow>(out.at(0));
  Expect(create.kind == app::WindowKind::kNormal);
  Expect(create.x == 0 && create.y == 0 && create.anchor == -1);
  Expect(window.model.Kind() == WindowKind::kNormal);
}

// The titles the `set-title` messages carry, and the title of the creation.
std::vector<std::string> Titles(const std::vector<Outbound> &out) {
  std::vector<std::string> titles;
  for (const auto &outbound : out) {
    if (Is<app::SetTitle>(outbound)) {
      titles.push_back(As<app::SetTitle>(outbound).title);
    }
  }
  return titles;
}

std::string CreatedAs(const std::vector<Outbound> &out) {
  for (const auto &outbound : out) {
    if (Is<app::CreateWindow>(outbound)) {
      return As<app::CreateWindow>(outbound).title;
    }
  }
  return {};
}

// Covers: desktop R68: a title set after the window was sent goes as
// `set-title`, the latest of several once, and an unchanged one nothing.
void TestATitleSetAfterTheWindowIsSentIsSentOnceAsSetTitle() {
  Window window;
  (void)window.Send();
  Expect(window.model.SetTitle("Other").has_value());
  Expect(window.model.SetTitle("Latest").has_value());
  Expect(window.model.Dirty());

  const auto out = window.Send();

  Expect(out.size() == 1);
  Expect(Titles(out) == (std::vector<std::string>{"Latest"}));
  Expect(window.Send().empty());
  Expect(window.model.SetTitle("Latest").has_value());
  Expect(!window.model.Dirty());
  Expect(window.model.SetTitle("Title").has_value());
  Expect(Titles(window.Send()) == (std::vector<std::string>{"Title"}));
}

// Covers: desktop R68: a title set before the window was sent is in its
// creation, and a replay creates the window with the latest title.
void TestTheLatestTitleIsInTheCreationAndInAReplay() {
  Window window;
  Expect(window.model.SetTitle("First").has_value());
  const auto out = window.Send();
  Expect(out.size() == 2);
  Expect(Titles(out).empty());
  Expect(CreatedAs(out) == "First");

  Expect(window.model.SetTitle("Second").has_value());
  (void)window.Send();
  const auto replay = window.model.Replay();
  Expect(CreatedAs(replay) == "Second");
  Expect(Titles(replay).empty());
  Expect(window.Send().empty());
}

// Covers: desktop R68: a title that is not 1 to 128 bytes, or that the turn
// has no room to send, is refused and changes nothing.
void TestATitleThatBreaksARuleIsRefusedAndChangesNothing() {
  Window window;
  (void)window.Send();
  Expect(Refused(window.model.SetTitle(""), Error::kOutOfRange));
  Expect(Refused(window.model.SetTitle(std::string(129, 'x')),
                 Error::kOutOfRange));
  Expect(!window.model.Dirty());
  Expect(window.model.SetTitle(std::string(128, 'x')).has_value());
  (void)window.Send();

  window.pending.Add(4096);
  Expect(Refused(window.model.SetTitle("Late"), Error::kTooManyChanges));
  window.pending.Reset();
  Expect(!window.model.Dirty());
  Expect(window.Send().empty());
}

void TestEveryRuleMapsToItsOwnError() {
  std::vector<Error> seen;
  seen.reserve(static_cast<std::uint8_t>(scene::Rule::kCount));
  for (std::uint8_t at = 0; at < static_cast<std::uint8_t>(scene::Rule::kCount);
       ++at) {
    seen.push_back(
        solibre::toolkit::detail::ErrorFor(static_cast<scene::Rule>(at)));
  }
  for (std::size_t one = 0; one < seen.size(); ++one) {
    for (std::size_t two = one + 1; two < seen.size(); ++two) {
      // The rules of owners, anchors and pop-ups share the range error.
      Expect(seen.at(one) != seen.at(two) ||
             seen.at(one) == Error::kOutOfRange);
    }
  }
  Expect(solibre::toolkit::detail::ErrorFor(scene::Rule::kTooManyChanges) ==
         Error::kTooManyChanges);
  Expect(solibre::toolkit::detail::ErrorFor(scene::Rule::kUnknownRole) ==
         Error::kUnknownRole);
  Expect(solibre::toolkit::detail::ErrorFor(scene::Rule::kRowHeld) ==
         Error::kRowHeld);
  Expect(solibre::toolkit::detail::ErrorFor(scene::Rule::kTooManyMenus) ==
         Error::kTooManyMenus);
  Expect(solibre::toolkit::detail::ErrorFor(scene::Rule::kMenuTitleInvalid) ==
         Error::kMenuTitleInvalid);
  Expect(solibre::toolkit::detail::ErrorFor(scene::Rule::kMenuItemInvalid) ==
         Error::kMenuItemInvalid);
  Expect(solibre::toolkit::detail::ErrorFor(scene::Rule::kMenuItemRepeated) ==
         Error::kMenuItemRepeated);
  Expect(solibre::toolkit::detail::ErrorFor(scene::Rule::kShortcutInvalid) ==
         Error::kShortcutInvalid);
  Expect(solibre::toolkit::detail::ErrorFor(scene::Rule::kShortcutRepeated) ==
         Error::kShortcutRepeated);
  Expect(solibre::toolkit::detail::ErrorFor(scene::Rule::kTooManyGrids) ==
         Error::kLimit);
  Expect(solibre::toolkit::detail::ErrorFor(scene::Rule::kWindowTooSmall) ==
         Error::kWindowTooSmall);
}

void TestTheRootIsTheWindowsNodeWithTheWindowRole() {
  Window window;
  Expect(window.model.Root().Id() == 0);
  Expect(window.model.Root().Props().item.role == "window");
  Expect(window.model.Find(0) == &window.model.Root());
  Expect(window.model.Id() == 1);
  Expect(window.model.Events() == &window.events);
}

void TestTheRootIsAColumnThatStretchesItsContent() {
  Window window;
  const auto out = window.Send();
  const auto &set = As<app::SetBox>(out.at(1));
  Expect(set.direction == app::Direction::kColumn);
  Expect(set.align == app::Align::kStretch);
}

void TestResizingRecordsTheLatestSize() {
  Window window;
  Expect(window.model.CurrentSize() == (Size{.width = 400, .height = 300}));
  window.model.SetSize(Size{.width = 500, .height = 350});
  Expect(window.model.CurrentSize() == (Size{.width = 500, .height = 350}));
}

void TestAFieldAmendmentIsSentAndOneThatBreaksARuleIsNot() {
  Window window;
  const Node field = Add(window.model.Root(), Kind::kField);
  Expect(field->Edit([](Properties &p) { p.max_length = 5; }).has_value());
  (void)window.Send();

  Expect(field->Amend("ab"));
  const auto out = window.Send();
  Expect(As<app::SetField>(out.at(0)).text == "ab");
  Expect(CountOf<app::SetFieldText>(out) == 1);
  // An amendment that breaks a rule is not applied: the text stands.
  Expect(!field->Amend("toolong"));
  Expect(field->Props().text == "ab");
  Expect(window.Send().empty());
  // The text is counted as text the window holds.
  Expect(window.model.Counts().text_bytes == 2);
}

void TestARecordBuiltOutsideAWindowIsTestedWhenItsSubtreeJoins() {
  Window window;
  Properties text_record;
  text_record.text = std::string(4097, 'x');
  NodeState text(Kind::kText, text_record, nullptr);
  Properties field_record;
  field_record.text = std::string(1025, 'x');
  NodeState field(Kind::kField, field_record, nullptr);
  Node parent = MakeNode(Kind::kBox);
  Expect(parent->Adopt(field).has_value());

  Expect(Refused(window.model.Root().Adopt(text), Error::kTextTooLong));
  Expect(Refused(window.model.Root().Adopt(*parent), Error::kFieldTextTooLong));

  Expect(text.Window() == nullptr && parent->Window() == nullptr);
  Expect(window.model.NodeCount() == 1);
  Expect(window.Send().size() == 2);
}

void TestARefusedEditLeavesTheWindowsCountsAlone() {
  Window window;
  const Node text = Add(window.model.Root(), Kind::kText);
  Expect(text->Edit([](Properties &p) { p.text = "abc"; }).has_value());
  Expect(Refused(
      text->Edit([](Properties &p) { p.text = std::string(5000, 'x'); }),
      Error::kTextTooLong));
  Expect(window.model.Counts().text_bytes == 3);
}

// Covers: toolkit-demo R56: a replacement that cannot join changes nothing,
// even when the child it would replace is too big to be put back afterwards.
void TestAReplacementThatCannotJoinLeavesAnOldChildOfAnyBigSizeAlone() {
  Window window;
  Node old_child = Add(window.model.Root(), Kind::kBox);
  std::vector<Node> grandchildren;
  for (int index = 0; index < 2100; ++index) {
    grandchildren.push_back(Add(*old_child, Kind::kBox));
    if (index % 1000 == 999) {
      Expect(!window.Send().empty());
    }
  }
  Expect(!window.Send().empty());
  Properties field_record;
  field_record.text = std::string(1025, 'x');
  NodeState next(Kind::kField, field_record, nullptr);

  const auto replaced =
      edit::ReplaceChild(window.model.Root(), old_child.get(), next);

  Expect(Refused(replaced, Error::kFieldTextTooLong));
  Expect(old_child->Parent() == &window.model.Root());
  Expect(window.model.NodeCount() == 2102);
  Expect(window.Send().empty());
}

// A window of a field, a second field and a list of ten rows, sent.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct FocusWindow {
  Window window;
  Node field = MakeNode(Kind::kField);
  Node other = MakeNode(Kind::kField);
  Node list = MakeNode(Kind::kList);

  FocusWindow() {
    Expect(window.model.Root().Adopt(*field).has_value());
    Expect(window.model.Root().Adopt(*other).has_value());
    Expect(window.model.Root().Adopt(*list).has_value());
    Expect(list->Edit([](Properties &p) { p.rows = 10; }).has_value());
    (void)window.Send();
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// Covers: files-app R42: a field is in the first focus until it says
// otherwise, which is sent with the rest of its properties.
void TestAFieldSaysWhetherItMayTakeTheFirstFocus() {
  FocusWindow focus;
  const Node added = MakeNode(Kind::kField);
  const auto out = focus.window.SendAfterAdopting(*added);
  Expect(As<app::SetField>(out.back()).first_focus);
  Expect(added->Edit([](Properties &p) { p.first_focus = false; }).has_value());
  const auto later = focus.window.Send();
  Expect(!As<app::SetField>(later.back()).first_focus);
}

// Covers: files-app R37: a focus request is sent after the commit's other
// messages, as `focus-field` for the field.
void TestAFocusRequestIsSentAfterTheTurnsOtherMessages() {
  FocusWindow focus;
  Expect(!focus.window.model.Dirty());
  focus.field->RequestFocus();
  Expect(focus.window.model.Dirty());
  Expect(focus.other->Edit([](Properties &p) { p.text = "x"; }).has_value());
  const auto out = focus.window.Send();
  Expect(out.size() == 3);
  Expect(Is<app::SetField>(out.at(0)) && Is<app::SetFieldText>(out.at(1)));
  Expect(Is<app::FocusField>(out.at(2)));
  Expect(As<app::FocusField>(out.at(2)).window == 1);
  Expect(As<app::FocusField>(out.at(2)).node == focus.field->Id());
  Expect(!focus.window.model.Dirty());
}

// Covers: files-app R37, R43: the last of a turn's requests wins.
void TestTheLastFocusRequestOfATurnWins() {
  FocusWindow focus;
  focus.field->RequestFocus();
  focus.other->RequestFocus();
  auto out = focus.window.Send();
  Expect(out.size() == 1);
  Expect(As<app::FocusField>(out.at(0)).node == focus.other->Id());

  focus.field->RequestFocus();
  focus.window.model.RequestClearFocus();
  out = focus.window.Send();
  Expect(out.size() == 1);
  Expect(Is<app::ClearFocus>(out.at(0)));
  Expect(As<app::ClearFocus>(out.at(0)).window == 1);

  focus.window.model.RequestClearFocus();
  focus.field->RequestFocus();
  out = focus.window.Send();
  Expect(out.size() == 1 && Is<app::FocusField>(out.at(0)));
}

// Covers: files-app R37: a field in no window, one removed or disabled
// before the turn is sent, and a node that is no field take no focus.
void TestAFocusRequestIsDroppedForAFieldThatCannotTakeIt() {
  FocusWindow focus;
  const Node free = MakeNode(Kind::kField);
  free->RequestFocus();
  Expect(!focus.window.model.Dirty());
  focus.list->RequestFocus();
  Expect(!focus.window.model.Dirty());

  focus.field->RequestFocus();
  focus.window.model.Root().Release(*focus.field);
  Expect(focus.window.Send().size() == 1);
  Expect(!focus.window.model.Dirty());

  focus.other->RequestFocus();
  Expect(focus.other->Edit([](Properties &p) { p.item.enabled = false; })
             .has_value());
  const auto out = focus.window.Send();
  Expect(out.size() == 1 && Is<app::SetField>(out.at(0)));
}

// Covers: files-app R37: a field removed after a request does not hand its
// id, taken by a new node, the request.
void TestARemovedFieldsRequestIsNotTheNextNodesWithItsId() {
  FocusWindow focus;
  focus.field->RequestFocus();
  focus.window.model.Root().Release(*focus.field);
  (void)focus.window.Send();
  const Node next = MakeNode(Kind::kField);
  const auto out = focus.window.SendAfterAdopting(*next);
  Expect(out.size() == 2);
  Expect(Is<app::NodeAdd>(out.at(0)) && Is<app::SetField>(out.at(1)));
}

// Covers: files-app R37: a request counts in the turn's messages.
void TestAFocusRequestCountsInTheTurnsMessages() {
  FocusWindow focus;
  const std::size_t before = focus.window.pending.Count();
  focus.field->RequestFocus();
  focus.other->RequestFocus();
  Expect(focus.window.pending.Count() == before + 1);
}

// Covers: basic-widgets R11: a request of a node that leaves is never sent, so
// it no longer counts in the turn's messages.
void TestARequestOfANodeThatLeftIsNotCounted() {
  FocusWindow focus;
  const Node view = MakeNode(Kind::kScroll);
  const Node target = MakeNode(Kind::kBox);
  Expect(focus.window.model.Root().Adopt(*view).has_value());
  Expect(view->Adopt(*target).has_value());
  (void)focus.window.Send();
  // Each removal is the one message left.
  std::size_t before = focus.window.pending.Count();
  focus.field->RequestFocus();
  focus.window.model.Root().Release(*focus.field);
  Expect(focus.window.pending.Count() == before + 1);

  before = focus.window.pending.Count();
  Expect(focus.list->ScrollTo(4).has_value());
  focus.window.model.Root().Release(*focus.list);
  Expect(focus.window.pending.Count() == before + 1);

  before = focus.window.pending.Count();
  Expect(view->ScrollToNode(*target).has_value());
  view->Release(*target);
  Expect(focus.window.pending.Count() == before + 1);

  Expect(view->Adopt(*target).has_value());
  (void)focus.window.Send();
  before = focus.window.pending.Count();
  Expect(view->ScrollToNode(*target).has_value());
  focus.window.model.Root().Release(*view);
  Expect(focus.window.pending.Count() == before + 1);
}

// Covers: basic-widgets R11: a node that leaves and comes back in the same turn
// asks again, and what is sent stays counted.
void TestARequestAskedAgainByANodeThatCameBackCounts() {
  FocusWindow focus;
  focus.field->RequestFocus();
  focus.window.model.Root().Release(*focus.field);
  Expect(focus.window.model.Root().Adopt(*focus.field).has_value());
  const std::size_t before = focus.window.pending.Count();
  focus.field->RequestFocus();
  Expect(focus.window.pending.Count() == before + 1);
}

// Covers: files-app R37, R38: a worker that knows nothing of the window is
// told what the turn asked after the whole window, and nothing stays pending.
void TestAReplayCarriesTheTurnsFocusRequestAndScrolls() {
  FocusWindow focus;
  focus.field->RequestFocus();
  Expect(focus.list->ScrollTo(4).has_value());
  const auto out = focus.window.model.Replay();
  Expect(out.size() >= 3);
  Expect(Is<app::FocusField>(out.at(out.size() - 2)));
  Expect(Is<app::ScrollToRow>(out.at(out.size() - 1)));
  Expect(!focus.window.model.Dirty());
}

// Covers: files-app R38: a scroll to a row is sent after the turn's other
// messages, the last of each list winning.
void TestAScrollToARowIsSentAfterTheTurnsOtherMessages() {
  FocusWindow focus;
  Expect(focus.list->ScrollTo(3).has_value());
  Expect(focus.list->ScrollTo(7).has_value());
  focus.field->RequestFocus();
  Expect(focus.window.model.Dirty());
  const auto out = focus.window.Send();
  Expect(out.size() == 2);
  Expect(Is<app::FocusField>(out.at(0)));
  Expect(Is<app::ScrollToRow>(out.at(1)));
  const auto &scroll = As<app::ScrollToRow>(out.at(1));
  Expect(scroll.window == 1 && scroll.node == focus.list->Id());
  Expect(scroll.row == 7);
  Expect(!focus.window.model.Dirty());
}

// Covers: files-app R38: a row at or past the count is refused and sends
// nothing, and a list that has left the window sends none.
void TestAScrollPastTheCountIsRefusedAndARemovedListSendsNone() {
  FocusWindow focus;
  Expect(Refused(focus.list->ScrollTo(10), Error::kOutOfRange));
  Expect(Refused(focus.list->ScrollTo(4000000000U), Error::kOutOfRange));
  Expect(!focus.window.model.Dirty());
  Expect(focus.list->ScrollTo(9).has_value());
  focus.window.model.Root().Release(*focus.list);
  Expect(focus.window.Send().size() == 1);
  const Node free = MakeNode(Kind::kList);
  Expect(Refused(free->ScrollTo(0), Error::kOutOfRange));
}

// Covers: files-app R38: a list that holds fewer rows by the time the turn is
// sent sends no scroll.
void TestAScrollToARowTheListNoLongerHasSendsNone() {
  FocusWindow focus;
  Expect(focus.list->ScrollTo(9).has_value());
  Expect(focus.list->Edit([](Properties &p) { p.rows = 5; }).has_value());
  const auto out = focus.window.Send();
  Expect(out.size() == 1 && Is<app::SetList>(out.at(0)));
}

void TestAWindowHoldsOneGridAndASecondIsRefusedWithLimit() {
  Window window;
  const Node first = Add(window.model.Root(), Kind::kGrid);
  Node second = MakeNode(Kind::kGrid);

  const auto result = window.model.Root().Adopt(*second);

  Expect(Refused(result, Error::kLimit));
  Expect(second->Window() == nullptr);
  Expect(window.model.Root().Children().size() == 1);
}

void TestASecondGridInOneSubtreeIsRefusedWhole() {
  Window window;
  Node outer = MakeNode(Kind::kBox);
  const Node one = Add(*outer, Kind::kGrid);
  const Node two = Add(*outer, Kind::kGrid);

  const auto result = window.model.Root().Adopt(*outer);

  Expect(Refused(result, Error::kLimit));
  Expect(outer->Window() == nullptr);
}

void TestAGridThatLeavesLetsAnotherJoin() {
  Window window;
  {
    const Node first = Add(window.model.Root(), Kind::kGrid);
    Node refused = MakeNode(Kind::kGrid);
    Expect(Refused(window.model.Root().Adopt(*refused), Error::kLimit));
  }
  // `first` went out of its window with its node: a new grid is the one.
  Node again = MakeNode(Kind::kGrid);
  Expect(window.model.Root().Adopt(*again).has_value());
}

// Covers: spreadsheet R33, R49
void TestAGroupThatCannotBeBuiltSendsNothingNamesItsGridAndGoesNextFlush() {
  Window window;
  solibre::toolkit::testing::SwitchedMemory memory;
  Node grid = MakeNode(Kind::kGrid);
  grid->UseGridMemory(memory);
  Expect(window.model.Root().Adopt(*grid).has_value());
  Expect(grid->Grid()
             ->Set({.row = 0, .column = 0}, "kept",
                   solibre::toolkit::CellKind::kStart)
             .has_value());
  memory.Fail(true);

  const auto out = window.Send();

  Expect(CountOf<app::SetCells>(out) == 0);
  const auto refused = window.model.TakeRefusedGrids();
  Expect(refused.size() == 1 && refused.front() == grid->Id());
  Expect(window.model.TakeRefusedGrids().empty());
  // The cells stay changed for the next group, which goes with the app's next
  // cell set.
  memory.Fail(false);
  grid->GridQueued();
  const auto again = window.Send();
  Expect(CountOf<app::SetCells>(again) == 1);
  Expect(window.model.TakeRefusedGrids().empty());
}

void TestAGridMayReplaceTheGridItHolds() {
  Window window;
  const Node old_grid = Add(window.model.Root(), Kind::kGrid);
  const Node next = MakeNode(Kind::kGrid);

  Expect(
      window.model.Root().CheckReplacement(old_grid.get(), *next).has_value());
  Expect(Refused(window.model.Root().CheckReplacement(nullptr, *next),
                 Error::kLimit));
}

// Covers: toolkit-parts R51: a field or text area that leaves the window is
// told to the window's events, a box is not.
void TestAFieldOrAreaLeavingTheWindowIsToldToItsEvents() {
  Window window;
  Node field = Add(window.model.Root(), Kind::kField);
  Node area = Add(window.model.Root(), Kind::kTextArea);
  Node box = Add(window.model.Root(), Kind::kBox);
  const std::uint32_t field_id = field->Id();
  const std::uint32_t area_id = area->Id();
  window.Send();
  window.model.Root().Release(*field);
  window.model.Root().Release(*area);
  window.model.Root().Release(*box);
  Expect((window.events.left == std::vector<std::uint32_t>{field_id, area_id}));
  Expect(window.events.boxes_left.empty());
}

// Covers: canvas-slider R9, R18: a box that takes presses, and leaves the
// window, is told to the window's events.
void TestABoxThatTakesPressesLeavingIsToldToTheWindowsEvents() {
  Window window;
  Node box = Add(window.model.Root(), Kind::kBox);
  Expect(TakePresses(*box).has_value());
  const std::uint32_t box_id = box->Id();
  window.Send();
  window.model.Root().Release(*box);
  Expect((window.events.boxes_left == std::vector<std::uint32_t>{box_id}));
}

// The `label-for` of the text with id `id` in what was sent, or -2 when none.
std::int32_t LabelForOf(const std::vector<Outbound> &out, std::uint32_t id) {
  for (const Outbound &outbound : out) {
    if (Is<app::SetText>(outbound) && As<app::SetText>(outbound).node == id) {
      return As<app::SetText>(outbound).label_for;
    }
  }
  return -2;
}

// Covers: toolkit-polish R15, R20: a text linked to a control in its window
// sends the control's id as its `label-for`, and -1 when unlinked.
void TestALinkedTextSendsItsControlsId() {
  Window window;
  Node text = Add(window.model.Root(), Kind::kText);
  Node control = Add(window.model.Root(), Kind::kButton);
  Expect(text->SetLabelFor(control.get()).has_value());
  const auto out = window.Send();
  Expect(LabelForOf(out, text->Id()) ==
         static_cast<std::int32_t>(control->Id()));
  Expect(text->SetLabelFor(nullptr).has_value());
  Expect(LabelForOf(window.Send(), text->Id()) == -1);
}

// Covers: toolkit-polish R15: a text cannot be linked to itself or to a text,
// and a refused link changes nothing.
void TestATextCannotBeLinkedToATextOrItself() {
  Window window;
  Node text = Add(window.model.Root(), Kind::kText);
  const Node other = Add(window.model.Root(), Kind::kText);
  Node control = Add(window.model.Root(), Kind::kButton);
  Expect(text->SetLabelFor(control.get()).has_value());
  Expect(Refused(text->SetLabelFor(text.get()), Error::kOutOfRange));
  Expect(Refused(text->SetLabelFor(other.get()), Error::kOutOfRange));
  Expect(text->LabelFor() == control.get());
  Expect(control->Labels() == std::vector<NodeState *>{text.get()});
}

// Covers: toolkit-polish R19: a control destroyed before its label ends the
// link, and the label sends -1; a label destroyed first leaves the control
// with no labels.
void TestEitherEndsDestructionEndsTheLink() {
  Window window;
  Node text = Add(window.model.Root(), Kind::kText);
  auto control =
      std::make_unique<NodeState>(Kind::kButton, Properties{}, nullptr);
  Expect(window.model.Root().Adopt(*control).has_value());
  Expect(text->SetLabelFor(control.get()).has_value());
  window.Send();
  window.model.Root().Release(*control);
  control.reset();
  Expect(text->LabelFor() == nullptr);
  Expect(LabelForOf(window.Send(), text->Id()) == -1);

  Node kept = Add(window.model.Root(), Kind::kButton);
  auto label = std::make_unique<NodeState>(Kind::kText, Properties{}, nullptr);
  Expect(window.model.Root().Adopt(*label).has_value());
  Expect(label->SetLabelFor(kept.get()).has_value());
  label.reset();
  Expect(kept->Labels().empty());
}

// Covers: toolkit-polish R20: a link counts only while both ends are in the
// window: the text sends -1 until the control joins, and again once it leaves.
void TestALinkCountsOnlyWhileBothEndsAreInTheWindow() {
  Window window;
  Node text = Add(window.model.Root(), Kind::kText);
  Node control = MakeNode(Kind::kButton);
  Expect(text->SetLabelFor(control.get()).has_value());
  Expect(LabelForOf(window.Send(), text->Id()) == -1);
  Expect(window.model.Root().Adopt(*control).has_value());
  Expect(LabelForOf(window.Send(), text->Id()) ==
         static_cast<std::int32_t>(control->Id()));
  window.model.Root().Release(*control);
  Expect(LabelForOf(window.Send(), text->Id()) == -1);
}

// The label of the button with id `id` in what was sent, or "-" when none.
std::string LabelOf(const std::vector<Outbound> &out, std::uint32_t id) {
  for (const Outbound &outbound : out) {
    if (Is<app::SetButton>(outbound) &&
        As<app::SetButton>(outbound).node == id) {
      return As<app::SetButton>(outbound).item.label;
    }
  }
  return "-";
}

// Covers: toolkit-polish R18: a control with linked labels is named by their
// texts joined by a space, in link order, and is sent again when a label's
// text or link changes.
void TestAControlIsNamedByItsLabelsInLinkOrder() {
  Window window;
  Node second = Add(window.model.Root(), Kind::kText);
  Node first = Add(window.model.Root(), Kind::kText);
  Node control = Add(window.model.Root(), Kind::kButton);
  Expect(edit::SetText(*first, "Name").has_value());
  Expect(edit::SetText(*second, "(required)").has_value());
  Expect(first->SetLabelFor(control.get()).has_value());
  Expect(second->SetLabelFor(control.get()).has_value());
  Expect(LabelOf(window.Send(), control->Id()) == "Name (required)");
  Expect(edit::SetText(*second, "(needed)").has_value());
  Expect(LabelOf(window.Send(), control->Id()) == "Name (needed)");
  Expect(first->SetLabelFor(nullptr).has_value());
  Expect(LabelOf(window.Send(), control->Id()) == "(needed)");
}

// Covers: toolkit-polish R18: the name the app gives with SetLabel wins.
void TestTheAppsOwnNameBeatsLinkedLabels() {
  Window window;
  Node text = Add(window.model.Root(), Kind::kText);
  Node control = Add(window.model.Root(), Kind::kButton);
  Expect(edit::SetText(*text, "Linked").has_value());
  Expect(edit::SetLabel(*control, "Own").has_value());
  Expect(text->SetLabelFor(control.get()).has_value());
  Expect(LabelOf(window.Send(), control->Id()) == "Own");
}

// Covers: toolkit-polish R18: the joined name is cut at 256 bytes on a code
// point boundary.
void TestTheJoinedNameIsCutOnACodePointBoundary() {
  Window window;
  Node text = Add(window.model.Root(), Kind::kText);
  Node control = Add(window.model.Root(), Kind::kButton);
  // 255 bytes, then a two-byte character straddling the limit.
  Expect(edit::SetText(*text, std::string(255, 'a') + "\xC3\xA9").has_value());
  Expect(text->SetLabelFor(control.get()).has_value());
  Expect(LabelOf(window.Send(), control->Id()) == std::string(255, 'a'));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAControlIsNamedByItsLabelsInLinkOrder();
  TestTheAppsOwnNameBeatsLinkedLabels();
  TestTheJoinedNameIsCutOnACodePointBoundary();
  TestALinkCountsOnlyWhileBothEndsAreInTheWindow();
  TestATextCannotBeLinkedToATextOrItself();
  TestEitherEndsDestructionEndsTheLink();
  TestALinkedTextSendsItsControlsId();
  TestARecordBuiltOutsideAWindowIsTestedWhenItsSubtreeJoins();
  TestTheRootIsAColumnThatStretchesItsContent();
  TestTheFirstFlushCreatesTheWindowAndSetsItsRoot();
  TestANewNodeIsAddedThenSetWithTheNextId();
  TestAParentIsAnnouncedBeforeItsChildren();
  TestOnlyAChangedNodeIsSetAgain();
  TestABoxThatTakesPressesIsSetSo();
  TestSharesThatDoNotAllFitTheTransactionChangeNothing();
  TestABoxMadeAControlIsSetSo();
  TestAScrollViewsAxesAndCenterKeepingAreSetSo();
  TestAReplayCarriesTheBoxesAndScrollViewsSettings();
  TestEachKindIsSetWithItsOwnMessage();
  TestATextAreaIsAddedSetAndItsTextSentOnce();
  TestASetWhileOneIsOutstandingWaitsForTheAnswer();
  TestAnAreaSetBeforeItJoinsIsSentWithItsAdd();
  TestAnAreaSetCountsAsAChange();
  TestAnAreaChangeGoesOutAsChangeAreaText();
  TestALongAreaChangeGoesInSealedMemory();
  TestAreaMessagesGoOutInOrderWithOneCaretInARow();
  TestAnAreaNotYetSentSendsNoQueuedChange();
  TestAnAreaMessageCountsAsAChange();
  TestAReplayGivesAnEditedAreaItsCopyAtSerialZero();
  TestAnAreaThatLeavesAndJoinsAgainSendsItsCopyAgain();
  TestACopyThatCannotBeSealedAgainIsLostAndSaid();
  TestAButtonIsSentWithItsHoverEvents();
  TestASurfaceIsSentWithItsSealedPixels();
  TestASurfaceIsSentWithItsAlpha();
  TestASurfaceWithNoPixelsSendsOnlyItsAdd();
  TestAChildInsertedBeforeASiblingNamesIt();
  TestAddedSiblingsKeepTheirOrderWhateverIsAnnounced();
  TestANewSiblingBeforeANewSiblingNamesTheNextAnnouncedOne();
  TestAListChildIsAddedAtItsRowWithNoBefore();
  TestARemovedNodeSendsOneRemoveForItsSubtree();
  TestANodeAddedAndRemovedInOneTurnSendsNothing();
  TestARemoveComesBeforeTheAddsOfTheSameFlush();
  TestAnIdIsReusedOnlyAfterItsRemovalWasSent();
  TestAnIdOfANodeTheWorkerNeverHeardOfIsReusedAtOnce();
  TestAllIdsOfARemovedSubtreeAreFreedAfterTheFlush();
  TestARemovedNodeCanJoinAgainWithAFreshId();
  TestTheLiveIdsStayBoundedWhileWidgetsComeAndGo();
  TestAReplayGivesTheWholeWindowAtItsLatestSize();
  TestASetFieldTextGoesOutWithTheCaretAtItsEnd();
  TestAReplaySendsEachFieldsLatestText();
  TestAReplayOfANodeNotYetSentGivesItWhole();
  TestAReplayBringsNoRemoveOfWhatTheOldWorkerHeld();
  TestASubtreeBuiltOutsideJoinsWithItsIdsInOrder();
  TestADestroyedNodeLeavesItsWindow();
  TestADestroyedModelLeavesItsNodesFree();
  TestATreeOutsideAWindowTakesChildrenAndEditsToo();
  TestAChildUnderAParentThatHoldsNothingIsRefused();
  TestAControlUnderAButtonIsRefused();
  TestABoxThatTakesPressesIsRefusedUnderAButtonHoweverDeep();
  TestABoxThatTakesTheFocusIsRefusedUnderAButton();
  TestAScrollHoldsOneChild();
  TestAListRowMustBeBelowTheRowsAndNotHeld();
  TestARowCountBelowAHeldRowIsRefused();
  TestAFieldSaysWhetherItMayTakeTheFirstFocus();
  TestAFocusRequestIsSentAfterTheTurnsOtherMessages();
  TestTheLastFocusRequestOfATurnWins();
  TestAFocusRequestIsDroppedForAFieldThatCannotTakeIt();
  TestARemovedFieldsRequestIsNotTheNextNodesWithItsId();
  TestAFocusRequestCountsInTheTurnsMessages();
  TestARequestOfANodeThatLeftIsNotCounted();
  TestARequestAskedAgainByANodeThatCameBackCounts();
  TestAReplayCarriesTheTurnsFocusRequestAndScrolls();
  TestAScrollToARowIsSentAfterTheTurnsOtherMessages();
  TestAScrollPastTheCountIsRefusedAndARemovedListSendsNone();
  TestAScrollToARowTheListNoLongerHasSendsNone();
  TestABeforeThatIsNotAChildOfTheParentIsRefused();
  TestABeforeUnderAListIsRefused();
  TestAMaximumBelowItsMinimumIsRefusedAndChangesNothing();
  TestAFieldsTextAndMaxLengthAreHeldToEachOther();
  TestAFieldsTextIsAtMost1024Bytes();
  TestATextIsAtMost4096Bytes();
  TestARoleMustBeAnAccessibilityRole();
  TestAWindowHoldsOnly256KiBOfText();
  TestASubtreeJoiningAFullWindowIsRefusedWhole();
  TestAWindowHolds4096Nodes();
  TestANodeBelow32LevelsIsRefused();
  TestASubtreeThatWouldGoTooDeepIsRefusedWhole();
  TestMoreThan4096ChangesInOneTurnAreRefused();
  TestANodeThatLeavesUnsentNoLongerCounts();
  TestANodeThatLeavesUnsentTakesAllItCounted();
  TestASentNodeThatLeavesCountsOnlyItsRemoval();
  TestANodeLeftOutOfASentTransactionTakesNothingBack();
  TestAnEditOfASentNodeCountsAsOneChange();
  TestAMotionCountsAsOneChangeEach();
  TestTheModelCountsMotionsAndRefusesThe257th();
  TestMotionsAreSentOnceAndReplayedAsTheyStand();
  TestATransitionOfDurationZeroRemovesItAndAStopRemovesAnAnimation();
  TestAMotionSentBeforeTheNodeJoinsIsSentWithItsAdd();
  TestTheDevicePixelsOfAllTheWindowsAreCheckedBeforeAWindowIsMade();
  TestWindowRulesAreCheckedBeforeAWindowIsMade();
  TestADesktopWindowHasItsKindsFloorAndLimit();
  TestAMenuWindowIsFittedAndTheDesktopHasThree();
  TestADesktopWindowsPlaceIsWithinTheScreensBounds();
  TestTheCreationCarriesTheKindThePlaceAndTheAnchor();
  TestAMenuWindowsListFollowsItsCreationInBatches();
  TestANormalWindowIsSentAsNormalWithNoAnchor();
  TestATitleSetAfterTheWindowIsSentIsSentOnceAsSetTitle();
  TestTheLatestTitleIsInTheCreationAndInAReplay();
  TestATitleThatBreaksARuleIsRefusedAndChangesNothing();
  TestEveryRuleMapsToItsOwnError();
  TestAWindowHoldsOneGridAndASecondIsRefusedWithLimit();
  TestASecondGridInOneSubtreeIsRefusedWhole();
  TestAGridThatLeavesLetsAnotherJoin();
  TestAGroupThatCannotBeBuiltSendsNothingNamesItsGridAndGoesNextFlush();
  TestAGridMayReplaceTheGridItHolds();
  TestTheRootIsTheWindowsNodeWithTheWindowRole();
  TestResizingRecordsTheLatestSize();
  TestAFieldAmendmentIsSentAndOneThatBreaksARuleIsNot();
  TestARefusedEditLeavesTheWindowsCountsAlone();
  TestAReplacementThatCannotJoinLeavesAnOldChildOfAnyBigSizeAlone();
  TestAFieldOrAreaLeavingTheWindowIsToldToItsEvents();
  TestABoxThatTakesPressesLeavingIsToldToTheWindowsEvents();
  return check_status();
}
