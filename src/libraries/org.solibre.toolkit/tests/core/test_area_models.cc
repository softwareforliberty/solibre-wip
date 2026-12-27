// Covers: file-tracking R40
//
// The models of the text areas, keyed by field: an edit applied to or
// reversed on the copy of the field it names, and no other.
#include "core/area_models.h"

#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support.h"
#include "core/area_copy.h"
#include "core/typing_record.h"
#include "core/typing_steps.h"
#include "protocol/app.h"

// The offsets and bytes below are test data.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::detail::AreaCopy;
using solibre::toolkit::detail::AreaModels;
using solibre::toolkit::detail::FieldKey;
using solibre::toolkit::detail::TextChange;
using solibre::toolkit::testing::FakeTextMemory;

constexpr FieldKey kFirst{1, 3};
constexpr FieldKey kSecond{1, 4};

std::string TextOf(const AreaCopy &copy) {
  return copy.Body()->Copy(0, copy.Body()->Size()).value();
}

void Seed(AreaCopy &copy, const std::string &text) {
  FakeTextMemory memory;
  app::AreaEdited edited;
  edited.serial = 1;
  edited.text = text;
  Expect(copy.Apply(edited, memory).has_value());
}

void TestAnEditIsAppliedAndReversedOnTheCopyOfItsField() {
  AreaCopy first;
  AreaCopy second;
  Seed(first, "ab");
  Seed(second, "ab");
  AreaModels models;
  models.Add(kFirst, first);
  models.Add(kSecond, second);
  const TextChange typed{.start = 2,
                         .removed = {},
                         .inserted = "c",
                         .caret_before = 2,
                         .anchor_before = 2,
                         .caret_after = 3,
                         .anchor_after = 3};

  models.Apply(kFirst, typed, false);
  Expect(TextOf(first) == "abc" && first.Caret() == 3);
  Expect(TextOf(second) == "ab");

  models.Apply(kFirst, typed, true);
  Expect(TextOf(first) == "ab" && first.Caret() == 2);
}

void TestAFieldWithoutACopyIsLeftAlone() {
  AreaCopy copy;
  AreaModels models;
  models.Add(kFirst, copy);
  models.Remove(kFirst);
  const TextChange typed{.start = 0,
                         .removed = {},
                         .inserted = "x",
                         .caret_before = 0,
                         .anchor_before = 0,
                         .caret_after = 1,
                         .anchor_after = 1};

  models.Apply(kFirst, typed, false);

  Expect(models.Find(kFirst) == nullptr);
  Expect(TextOf(copy).empty());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAnEditIsAppliedAndReversedOnTheCopyOfItsField();
  TestAFieldWithoutACopyIsLeftAlone();
  return check_status();
}
