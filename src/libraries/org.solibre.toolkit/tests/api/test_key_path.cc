// Covers: toolkit-showcase R4, R24
//
// The window's key path: a key goes to the key taker of the node that has the
// worker's focus (or of the node's nearest ancestor that has one) first, then
// a list with its keys on, then the window's key handler; the path names no
// widget type.
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"
#include "api/parts.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/ports.h"
#include "core/widget_node.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/button.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/widget.h"
#include "solibre/toolkit/window.h"

// The numbers are ids: the column is node 1, taker A node 2 and its button 3
// (its text 4), taker B node 5 and its button 6.
// jscpd:ignore-start (each file names the symbols it uses)
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Button;
using solibre::toolkit::Column;
using solibre::toolkit::Key;
using solibre::toolkit::Widget;
using solibre::toolkit::detail::Axis;
using solibre::toolkit::detail::BoxLook;
using solibre::toolkit::detail::Kind;
using solibre::toolkit::detail::Parts;
using solibre::toolkit::detail::TimePoint;
using solibre::toolkit::detail::WidgetNode;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Messages;
// jscpd:ignore-end

constexpr std::uint32_t kTakerA = 2;
constexpr std::uint32_t kButtonA = 3;
constexpr std::uint32_t kButtonB = 6;

// A widget of a box and a button that takes the keys of its focus, and writes
// its name in `log` for each it is offered.
class Taker final : public Widget {
 public:
  Taker(std::vector<std::string> &log, std::string name, bool takes)
      : Widget(std::make_unique<WidgetNode>(Kind::kBox, BoxLook(Axis::kRow))),
        button_(std::make_unique<Button>("Go")) {
    NameClass("Taker");
    [[maybe_unused]] const auto joined = Parts::Join(*this, *button_);
    Node().SetFocusKeyTaker(
        [&log, name = std::move(name), takes](const Key &, TimePoint) {
          log.push_back(name);
          return takes;
        });
  }
  Taker(const Taker &) = delete;
  Taker &operator=(const Taker &) = delete;
  Taker(Taker &&) = delete;
  Taker &operator=(Taker &&) = delete;
  ~Taker() override { LeaveParent(); }

 private:
  std::unique_ptr<Button> button_;
};

// Two takers in a column, A taking its keys when `a_takes`, and B never,
// pressed `focus` of the worker's, with the window's key handler heard in
// `handled`.
struct Rig {
  explicit Rig(bool a_takes) : window(harness.MakeWindow()) {
    auto column = window.SetContent(std::make_unique<Column>());
    Expect(column.has_value());
    Expect(static_cast<Column &>(column->get())
               .Add(std::make_unique<Taker>(log, "A", a_takes))
               .has_value());
    Expect(static_cast<Column &>(column->get())
               .Add(std::make_unique<Taker>(log, "B", false))
               .has_value());
    window.OnKey([this](const Key &) { ++handled; });
  }

  // Runs the window with a key press for each of `focuses`.
  void Press(const std::vector<std::int32_t> &focuses) {
    std::vector<solibre::toolkit::testing::Batch> keys;
    keys.reserve(focuses.size());
    for (const std::int32_t focus : focuses) {
      keys.emplace_back(Messages(app::Key{.window = 1,
                                          .keysym = 65,
                                          .text = "a",
                                          .pressed = true,
                                          .repeat = false,
                                          .modifiers = 0,
                                          .focus = focus}));
    }
    Expect(harness.Run(keys) == 1);
  }

  Harness harness;
  solibre::toolkit::Window &window;
  std::vector<std::string> log;
  int handled = 0;
};

void TestAKeyGoesToTheTakerOfTheFocusedControlAlone() {
  Rig rig(true);

  rig.Press({kButtonA});

  Expect(rig.log == (std::vector<std::string>{"A"}));
  Expect(rig.handled == 0);
}

void TestAKeyOfAnotherControlGoesToItsOwnTaker() {
  Rig rig(true);

  rig.Press({kButtonB});

  Expect(rig.log == (std::vector<std::string>{"B"}));
  Expect(rig.handled == 1);
}

void TestTheFocusedNodeItselfMayBeTheTaker() {
  Rig rig(true);

  rig.Press({kTakerA});

  Expect(rig.log == (std::vector<std::string>{"A"}));
}

void TestAKeyTheTakerLeavesGoesToTheWindowsKeyHandler() {
  Rig rig(false);

  rig.Press({kButtonA});

  Expect(rig.log == (std::vector<std::string>{"A"}));
  Expect(rig.handled == 1);
}

void TestAKeyWithNoFocusOrANodeThatIsNotThereReachesNoTaker() {
  Rig rig(true);

  rig.Press({-1, 99});

  Expect(rig.log.empty());
  Expect(rig.handled == 2);
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes)
}  // namespace

int main() {
  TestAKeyGoesToTheTakerOfTheFocusedControlAlone();
  TestAKeyOfAnotherControlGoesToItsOwnTaker();
  TestTheFocusedNodeItselfMayBeTheTaker();
  TestAKeyTheTakerLeavesGoesToTheWindowsKeyHandler();
  TestAKeyWithNoFocusOrANodeThatIsNotThereReachesNoTaker();
  return check_status();
}
