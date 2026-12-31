// Covers: basic-widgets R3, R31, R33, R45
//
// `InputDialog` with the real worker: the keys in its focused field, the caret,
// what is drawn, and a replaced worker.
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../services/org.solibre.display/tests/render/reference.h"
#include "../api/harness.h"
#include "../app_rig.h"
#include "../loopback_platform.h"
#include "../replaced_worker.h"
#include "core/layout.h"
#include "core/scene_tree.h"
#include "core/tokens.h"
#include "drawing/colour.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "solibre/toolkit/input_dialog.h"

// The numbers are ids, keysyms and the spec's sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::RectF;
using solibre::display::SizeD;
using solibre::display::Variant;
using solibre::testing::Expect;
using solibre::toolkit::InputDialog;
using solibre::toolkit::InputDialogOptions;
// jscpd:ignore-start (each test names the symbols it uses)
using solibre::toolkit::testing::AppStage;
using solibre::toolkit::testing::BoxOf;
using solibre::toolkit::testing::FocusWindow;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::kEscapeKey;
using solibre::toolkit::testing::kReturnKey;
using solibre::toolkit::testing::PressKey;
using solibre::toolkit::testing::TheCreatedWindow;
using solibre::toolkit::testing::TypeInto;
// jscpd:ignore-end

using Answers = std::vector<std::optional<std::string>>;

constexpr std::uint32_t kWindow = 1;
constexpr std::uint32_t kKeypadEnterKey = 0xff8d;
constexpr SizeD kSize{.width = 420, .height = 208};
// The text, the field and the default button, after the card's column, node 1.
constexpr std::uint32_t kText = 2;
constexpr std::uint32_t kField = 3;
constexpr std::uint32_t kOk = 7;

// An app that shows an input dialog of `options` and keeps its answers.
struct Rig : JoinedRig {
  explicit Rig(const InputDialogOptions &options = {})
      : JoinedRig(AppStage("")) {
    const auto shown = InputDialog::Show(joined.application, std::nullopt,
                                         "Rename", "New name:", options);
    Expect(shown.has_value());
    shown->get().OnAnswer([this](const std::optional<std::string> &answer) {
      answers.push_back(answer);
    });
  }

  [[nodiscard]] const solibre::display::Tree &Scene() {
    return Loop().Mirror().Committed(kWindow)->tree;
  }

  [[nodiscard]] RectF Box(std::uint32_t node) {
    return BoxOf(Worker().Laid(Scene(), kSize), node);
  }

  // What the tests read: a case's rig is plain values.
  // NOLINTNEXTLINE(misc-non-private-member-variables-in-classes)
  Answers answers;
};

// The field's props as the worker was last given them.
solibre::display::FieldProps FieldIn(const solibre::display::Tree &tree) {
  const auto *node = tree.Find(kField);
  Expect(node != nullptr);
  const auto *field =
      node != nullptr ? std::get_if<solibre::display::FieldProps>(&node->props)
                      : nullptr;
  Expect(field != nullptr);
  return field != nullptr ? *field : solibre::display::FieldProps{};
}

void TestEnterAndKeypadEnterInTheFieldAnswerOnce() {
  for (const std::uint32_t enter : {kReturnKey, kKeypadEnterKey}) {
    Rig rig({.start = "ab"});
    rig.Loop().Then([&rig, enter] {
      TypeInto(rig, kWindow, "c");
      PressKey(rig, kWindow, enter);
      PressKey(rig, kWindow, enter);
    });

    rig.RunWithNothingRejected();

    Expect(rig.answers == Answers{"abc"});
  }
}

void TestEscapeInTheFieldCancels() {
  Rig rig({.start = "ab"});
  rig.Loop().Then([&rig] {
    FocusWindow(rig, kWindow);
    PressKey(rig, kWindow, kEscapeKey);
  });

  rig.RunWithNothingRejected();

  Expect(rig.answers == Answers{std::nullopt});
}

void TestTheCaretIsAfterTheStartingText() {
  Rig rig({.start = "a.csv"});

  rig.RunWithNothingRejected();

  Expect(FieldIn(rig.Scene()).caret == 5);
}

void TestItIsLaidOutAt420By208() {
  Rig rig;

  rig.RunWithNothingRejected();

  const auto window = TheCreatedWindow(rig);
  Expect(window.width == 420 && window.height == 208);
  const RectF text = rig.Box(kText);
  const RectF field = rig.Box(kField);
  Expect(field.x == text.x && field.width == text.width);
  Expect(field.y == 100 && field.height == 36);
  Expect(rig.Box(kOk).y == 148);
}

void TestADisabledOkIsDrawnDisabledInBothVariants() {
  Rig rig({.check = [](const std::string & /*text*/) { return false; }});

  rig.RunWithNothingRejected();

  const RectF ok = rig.Box(kOk);
  for (const Variant variant : {Variant::kLight, Variant::kDark}) {
    const auto image = rig.Worker().Drawn(rig.Scene(), kSize, variant);
    const solibre::display::Colour fill = solibre::display::ResolveColour(
        rig.Worker().ThemeOf(), variant, "button.fill.disabled");
    // Left of the button's text, halfway down it.
    Expect((image.At(static_cast<int>(ok.x) + 4,
                     static_cast<int>(ok.y + (ok.height / 2))) &
            0xFFFFFFU) ==
           solibre::display::testing::Rgb(fill.red, fill.green, fill.blue));
  }
}

void TestAReplacedWorkerShowsTheSameDialog() {
  solibre::toolkit::testing::Harness harness;
  Expect(InputDialog::Show(harness.App(), std::nullopt, "Rename",
                           "New name:", {.start = "a.csv", .max_length = 9})
             .has_value());
  const auto replayed = solibre::toolkit::testing::SentToANewWorker(harness);
  solibre::toolkit::testing::Joined fresh(AppStage(""));

  solibre::toolkit::testing::GiveTheWorker(replayed, fresh);

  const auto &tree = fresh.loop->Mirror().Committed(kWindow)->tree;
  const solibre::display::FieldProps field = FieldIn(tree);
  Expect(field.text == "a.csv" && field.caret == 5 && field.max_length == 9);
  Expect(BoxOf(fresh.stage.Laid(tree, kSize), kOk).y == 148);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestEnterAndKeypadEnterInTheFieldAnswerOnce();
  TestEscapeInTheFieldCancels();
  TestTheCaretIsAfterTheStartingText();
  TestItIsLaidOutAt420By208();
  TestADisabledOkIsDrawnDisabledInBothVariants();
  TestAReplacedWorkerShowsTheSameDialog();
  return check_status();
}
