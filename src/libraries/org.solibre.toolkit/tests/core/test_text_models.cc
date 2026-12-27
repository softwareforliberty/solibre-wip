// Covers: file-tracking R39, R40
//
// The models of the fields and areas, keyed by field: an edit applied to or
// reversed on the model of the field it names, area or field, and no other.
#include "core/text_models.h"

#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support.h"
#include "core/area_copy.h"
#include "core/field_model.h"
#include "core/typing_record.h"
#include "core/typing_steps.h"
#include "protocol/app.h"

// The offsets and bytes below are test data.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (each file names the symbols it uses and seeds its copy)
namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::detail::AreaCopy;
using solibre::toolkit::detail::FieldKey;
using solibre::toolkit::detail::FieldModel;
using solibre::toolkit::detail::TextChange;
using solibre::toolkit::detail::TextModels;
using solibre::toolkit::testing::FakeTextMemory;

constexpr FieldKey kArea{1, 3};
constexpr FieldKey kField{1, 4};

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

// jscpd:ignore-end

// Typing "c" at the end of "ab".
const TextChange kTyped{.start = 2,
                        .removed = {},
                        .inserted = "c",
                        .caret_before = 2,
                        .anchor_before = 2,
                        .caret_after = 3,
                        .anchor_after = 3};

void TestAnEditGoesToTheAreaOrTheFieldItNames() {
  AreaCopy area;
  Seed(area, "ab");
  FieldModel field{.text = "ab", .caret = 2, .anchor = 2};
  TextModels models;
  models.AddArea(kArea, area);
  models.AddField(kField, field);

  models.Apply(kField, kTyped, false);
  Expect(field.text == "abc");
  Expect(TextOf(area) == "ab");
  models.Apply(kArea, kTyped, false);
  Expect(TextOf(area) == "abc");
}

void TestAFieldEditPutsTheCaretAndAnchorAfterIt() {
  FieldModel field{.text = "ab", .caret = 0, .anchor = 0};
  TextModels models;
  models.AddField(kField, field);
  models.Apply(kField, kTyped, false);
  Expect(field.caret == 3 && field.anchor == 3);
}

void TestAReversedFieldEditGivesBackTheTextAndTheCaretBefore() {
  FieldModel field{.text = "abc", .caret = 3, .anchor = 3};
  TextModels models;
  models.AddField(kField, field);
  models.Apply(kField, kTyped, true);
  Expect(field.text == "ab");
  Expect(field.caret == 2 && field.anchor == 2);
}

void TestAReplacementIsAppliedAndReversedOnAField() {
  FieldModel field{.text = "a-b", .caret = 2, .anchor = 1};
  const TextChange replaced{.start = 1,
                            .removed = "-",
                            .inserted = "xy",
                            .caret_before = 2,
                            .anchor_before = 1,
                            .caret_after = 3,
                            .anchor_after = 3};
  TextModels models;
  models.AddField(kField, field);
  models.Apply(kField, replaced, false);
  Expect(field.text == "axyb");
  models.Apply(kField, replaced, true);
  Expect(field.text == "a-b");
  Expect(field.caret == 2 && field.anchor == 1);
}

void TestAChangeThatDoesNotFitTheFieldChangesNothing() {
  FieldModel field{.text = "a", .caret = 1, .anchor = 1};
  TextModels models;
  models.AddField(kField, field);
  models.Apply(kField, kTyped, false);
  Expect(field.text == "a" && field.caret == 1);
}

void TestARemovedFieldHasNoModelAndANewOneReplacesTheOld() {
  FieldModel first{.text = "ab", .caret = 2, .anchor = 2};
  FieldModel second{.text = "ab", .caret = 2, .anchor = 2};
  TextModels models;
  models.AddField(kField, first);
  models.AddField(kField, second);
  models.Apply(kField, kTyped, false);
  Expect(first.text == "ab" && second.text == "abc");
  models.Remove(kField);
  models.Apply(kField, kTyped, false);
  Expect(second.text == "abc");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAnEditGoesToTheAreaOrTheFieldItNames();
  TestAFieldEditPutsTheCaretAndAnchorAfterIt();
  TestAReversedFieldEditGivesBackTheTextAndTheCaretBefore();
  TestAReplacementIsAppliedAndReversedOnAField();
  TestAChangeThatDoesNotFitTheFieldChangesNothing();
  TestARemovedFieldHasNoModelAndANewOneReplacesTheOld();
  return check_status();
}
