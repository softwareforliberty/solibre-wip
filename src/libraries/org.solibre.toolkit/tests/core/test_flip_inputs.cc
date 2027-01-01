// Covers: controls-state-in-app-part-1 R9
//
// Which flip control each message of one read is the last waiting input of.
#include "core/flip_inputs.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"
#include "../region_click.h"
#include "../support.h"
#include "core/node_state.h"
#include "protocol/app.h"
#include "scene/keysyms.h"
#include "scene/rules.h"

// The numbers are the node ids and message places of these tests.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
namespace {

namespace app = solibre::display::protocol::app;
namespace keysym = solibre::display::keysym;
using solibre::display::scene::Kind;
using solibre::testing::Expect;
using solibre::toolkit::detail::FlipInputs;
using solibre::toolkit::detail::NodeState;
using solibre::toolkit::testing::FakeNodeEvents;
using solibre::toolkit::testing::MakeNode;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::RegionClicked;

constexpr std::uint32_t kSwitch = 1;
constexpr std::uint32_t kCheckbox = 2;
constexpr std::uint32_t kFirst = 4;
constexpr std::uint32_t kSecond = 5;
constexpr std::uint32_t kButton = 6;

// A switch, a checkbox, a group of two radio options and a button, each with
// events of its own, numbered as above in window 1.
struct Controls {
  Controls() {
    for (NodeState *option : {first.get(), second.get()}) {
      Expect(option
                 ->Edit([](auto &record) {
                   record.choice_shape = app::ChoiceShape::kRadio;
                 })
                 .has_value());
      Expect(group->Adopt(*option).has_value());
    }
  }

  // The inputs of `messages`, which name these nodes.
  template <typename... Message>
  [[nodiscard]] FlipInputs Of(Message... messages) const {
    return FlipInputs(Messages(std::move(messages)...).messages,
                      [this](std::uint32_t, std::uint32_t id) {
                        const std::vector<const NodeState *> nodes{
                            nullptr,     flipper.get(), checkbox.get(),
                            group.get(), first.get(),   second.get(),
                            button.get()};
                        return id < nodes.size() ? nodes.at(id) : nullptr;
                      });
  }

  FakeNodeEvents flip_events;
  FakeNodeEvents check_events;
  FakeNodeEvents group_events;
  FakeNodeEvents first_events;
  FakeNodeEvents second_events;
  FakeNodeEvents button_events;
  std::unique_ptr<NodeState> flipper = MakeNode(Kind::kSwitch, &flip_events);
  std::unique_ptr<NodeState> checkbox = MakeNode(Kind::kChoice, &check_events);
  std::unique_ptr<NodeState> group = MakeNode(Kind::kBox, &group_events);
  std::unique_ptr<NodeState> first = MakeNode(Kind::kChoice, &first_events);
  std::unique_ptr<NodeState> second = MakeNode(Kind::kChoice, &second_events);
  std::unique_ptr<NodeState> button = MakeNode(Kind::kButton, &button_events);
};

// The press of `keysym` while `focus` has the focus.
app::Key Press(std::uint32_t keysym, std::int32_t focus) {
  return app::Key{.window = 1,
                  .keysym = keysym,
                  .text = "",
                  .pressed = true,
                  .repeat = false,
                  .modifiers = 0,
                  .focus = focus,
                  .time = 0};
}

// Whether `inputs` names `events`, or none when null, after message `index`.
bool Settles(const FlipInputs &inputs, std::size_t index,
             const FakeNodeEvents *events) {
  return inputs.SettledBy(index).get() == events;
}

void TestOnlyTheLastOfSeveralInputsOfAControlSettlesIt() {
  const Controls controls;
  const FlipInputs inputs =
      controls.Of(RegionClicked(1, kSwitch), RegionClicked(1, kSwitch),
                  RegionClicked(1, kSwitch));

  Expect(Settles(inputs, 0, nullptr) && Settles(inputs, 1, nullptr));
  Expect(Settles(inputs, 2, &controls.flip_events));
}

void TestTwoControlsInterleavedSettleEachAfterItsOwnLast() {
  const Controls controls;
  const FlipInputs inputs =
      controls.Of(RegionClicked(1, kSwitch), RegionClicked(1, kCheckbox),
                  RegionClicked(1, kSwitch), RegionClicked(1, kCheckbox));

  Expect(Settles(inputs, 0, nullptr) && Settles(inputs, 1, nullptr));
  Expect(Settles(inputs, 2, &controls.flip_events));
  Expect(Settles(inputs, 3, &controls.check_events));
}

void TestAnOptionsClickAndItsGroupsArrowAreOneControls() {
  const Controls controls;
  const FlipInputs inputs =
      controls.Of(RegionClicked(1, kSecond), Press(keysym::kDown, kFirst));

  Expect(Settles(inputs, 0, nullptr));
  Expect(Settles(inputs, 1, &controls.group_events));
}

void TestARepeatOfAnArrowIsAnInput() {
  const Controls controls;
  app::Key repeat = Press(keysym::kDown, kFirst);
  repeat.repeat = true;
  const FlipInputs inputs =
      controls.Of(Press(keysym::kDown, kFirst), std::move(repeat));

  Expect(Settles(inputs, 0, nullptr));
  Expect(Settles(inputs, 1, &controls.group_events));
}

void TestAnInputItsControlIgnoresIsCounted() {
  const Controls controls;
  Expect(
      controls.flipper->Edit([](auto &record) { record.item.enabled = false; })
          .has_value());
  const FlipInputs inputs = controls.Of(RegionClicked(1, kSwitch));

  Expect(Settles(inputs, 0, &controls.flip_events));
}

void TestNoOtherMessageIsAnInput() {
  const Controls controls;
  app::Key release = Press(keysym::kDown, kFirst);
  release.pressed = false;
  app::Region pressed = RegionClicked(1, kSwitch);
  pressed.kind = app::RegionKind::kPressed;
  const FlipInputs inputs = controls.Of(
      RegionClicked(1, kButton), std::move(release), pressed,
      Press(keysym::kSpace, kFirst), Press(keysym::kDown, kCheckbox),
      Press(keysym::kDown, -1), RegionClicked(1, 99));

  for (std::size_t at = 0; at < 7; ++at) {
    Expect(Settles(inputs, at, nullptr));
  }
}

void TestAControlDestroyedSinceGivesNone() {
  Controls controls;
  const FlipInputs inputs = controls.Of(RegionClicked(1, kSwitch));

  controls.flip_events.life.reset();

  Expect(Settles(inputs, 0, nullptr));
}

}  // namespace
// NOLINTEND(misc-non-private-member-variables-in-classes)
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestOnlyTheLastOfSeveralInputsOfAControlSettlesIt();
  TestTwoControlsInterleavedSettleEachAfterItsOwnLast();
  TestAnOptionsClickAndItsGroupsArrowAreOneControls();
  TestARepeatOfAnArrowIsAnInput();
  TestAnInputItsControlIgnoresIsCounted();
  TestNoOtherMessageIsAnInput();
  TestAControlDestroyedSinceGivesNone();
  return check_status();
}
