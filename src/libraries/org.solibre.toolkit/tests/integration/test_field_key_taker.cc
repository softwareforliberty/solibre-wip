// Covers: basic-widgets R45
//
// The keys the number field rests on, over the whole app and worker: a focus
// key taker around a focused `TextField` hears plain Up and Down, which neither
// the worker nor the field uses, and not Super+Up, which the field takes; and
// keypad Enter submits a plain field. The window's key handler hears none of
// the keys that were taken.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../app_rig.h"
#include "../loopback_platform.h"
#include "api/parts.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/ports.h"
#include "core/widget_node.h"
#include "solibre/toolkit/text_field.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/widget.h"
#include "solibre/toolkit/window.h"
// jscpd:ignore-end

// The numbers are keysyms.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::Key;
using solibre::toolkit::TextField;
using solibre::toolkit::Widget;
using solibre::toolkit::detail::Axis;
using solibre::toolkit::detail::BoxLook;
using solibre::toolkit::detail::Kind;
using solibre::toolkit::detail::Parts;
using solibre::toolkit::detail::TimePoint;
using solibre::toolkit::detail::WidgetNode;
using solibre::toolkit::testing::AppStage;
using solibre::toolkit::testing::FocusWindow;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::KeepFrames;
using solibre::toolkit::testing::PressKey;

constexpr std::uint32_t kWindow = 1;
constexpr std::uint32_t kUpKey = 0xff52;
constexpr std::uint32_t kDownKey = 0xff54;
constexpr std::uint32_t kKeypadEnterKey = 0xff8d;
constexpr std::uint32_t kSuperKey = 0xffeb;

// Whether `key` is one the cases press, the modifier keys aside.
bool IsPressed(const Key &key) {
  return key.keysym == kUpKey || key.keysym == kDownKey ||
         key.keysym == kKeypadEnterKey;
}

// A box of a field, whose focus key taker writes each key it is offered in
// `log` and takes it.
class Taker final : public Widget {
 public:
  explicit Taker(std::vector<std::uint32_t> &log)
      : Widget(std::make_unique<WidgetNode>(Kind::kBox, BoxLook(Axis::kRow))),
        field_(std::make_unique<TextField>()) {
    NameClass("Taker");
    Expect(Parts::Join(*this, *field_).has_value());
    Node().SetFocusKeyTaker([&log](const Key &key, TimePoint) {
      if (IsPressed(key)) {
        log.push_back(key.keysym);
      }
      return IsPressed(key);
    });
  }
  // jscpd:ignore-start (each widget says it is neither copied nor moved)
  Taker(const Taker &) = delete;
  Taker &operator=(const Taker &) = delete;
  Taker(Taker &&) = delete;
  Taker &operator=(Taker &&) = delete;
  ~Taker() override { LeaveParent(); }
  // jscpd:ignore-end

  [[nodiscard]] TextField &Field() { return *field_; }

 private:
  std::unique_ptr<TextField> field_;
};

// A window of a taker, whose field has the focus once the window does, with
// what the window's key handler heard of the keys pressed.
struct Rig : JoinedRig {
  Rig() : JoinedRig(AppStage("")) {
    KeepFrames(*this);
    auto window =
        joined.application.CreateWindow("Keys", {.width = 320, .height = 200});
    Expect(window.has_value());
    auto content = window->get().SetContent(std::make_unique<Taker>(taken));
    Expect(content.has_value());
    taker = &content->get();
    window->get().OnKey([this](const Key &key) {
      if (IsPressed(key)) {
        heard.push_back(key.keysym);
      }
    });
    Loop().Then([this] { FocusWindow(*this, kWindow); });
  }

  // Presses `keysym`, which makes `text`, once the steps before it have run.
  void Press(std::uint32_t keysym, const std::string &text = "") {
    Loop().Then(
        [this, keysym, text] { PressKey(*this, kWindow, keysym, text); });
  }

  Taker *taker = nullptr;
  std::vector<std::uint32_t> taken;
  std::vector<std::uint32_t> heard;
};

void TestAFocusKeyTakerHearsPlainUpAndDownFromAFocusedField() {
  Rig rig;
  rig.Press(kUpKey);
  rig.Press(kDownKey);

  rig.RunWithNothingRejected();

  Expect(rig.taken == (std::vector<std::uint32_t>{kUpKey, kDownKey}));
  Expect(rig.heard.empty());
}

void TestSuperUpGoesToTheFieldAndNotTheTaker() {
  Rig rig;
  rig.Press(kSuperKey);
  rig.Press(kUpKey);

  rig.RunWithNothingRejected();

  Expect(rig.taken.empty());
  Expect(rig.heard.empty());
}

void TestKeypadEnterSubmitsAPlainField() {
  Rig rig;
  int submitted = 0;
  rig.taker->Field().OnSubmitted([&submitted] { ++submitted; });
  rig.Press(kKeypadEnterKey, "\r");

  rig.RunWithNothingRejected();

  Expect(submitted == 1);
  Expect(rig.taken.empty());
  Expect(rig.heard.empty());
}

}  // namespace

int main() {
  TestAFocusKeyTakerHearsPlainUpAndDownFromAFocusedField();
  TestSuperUpGoesToTheFieldAndNotTheTaker();
  TestKeypadEnterSubmitsAPlainField();
  return check_status();
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes)
