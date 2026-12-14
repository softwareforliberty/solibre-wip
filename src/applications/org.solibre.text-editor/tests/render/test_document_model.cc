// Covers: text-editor R20, R24
//
// A document's view model: each edit of its text area is compared with the
// text it has saved, which `SetText`'s result and a save both set.
#include "document_model.h"

#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/harness.h"
#include "solibre/toolkit/area_text.h"
#include "solibre/toolkit/text_area.h"

namespace {

using solibre::testing::Expect;
using solibre::texteditor::DocumentModel;
using solibre::texteditor::Ending;
using solibre::toolkit::AreaText;
using solibre::toolkit::TextArea;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;

// A model, the texts it can be given, and what it told its owner.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Rig {
  Rig()
      : area(ContentOf<TextArea>(harness, harness.App())),
        model([this](bool edited) { told.push_back(edited); }) {}

  // The text of `bytes`, as a text area's `SetText` gives it.
  AreaText Text(const std::string &bytes) {
    const auto set = area.SetText(bytes);
    Expect(set.has_value());
    return set.value_or(AreaText());
  }

  Harness harness;
  TextArea &area;
  DocumentModel model;
  std::vector<bool> told;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

void TestATextLikeTheSavedOneIsNotEdited() {
  Rig rig;
  rig.model.SetSaved(rig.Text("one\ntwo"));

  rig.model.OnEdited(rig.Text("one\ntwo"));

  Expect(rig.told == std::vector<bool>{false});
}

void TestATextUnlikeTheSavedOneIsEdited() {
  Rig rig;
  rig.model.SetSaved(rig.Text("one\ntwo"));

  rig.model.OnEdited(rig.Text("one\ntwo!"));

  Expect(rig.told == std::vector<bool>{true});
}

void TestEditingBackToTheSavedTextIsNotEdited() {
  Rig rig;
  rig.model.SetSaved(rig.Text("abc"));

  rig.model.OnEdited(rig.Text("abcd"));
  rig.model.OnEdited(rig.Text("abc"));

  Expect(rig.told == (std::vector<bool>{true, false}));
}

void TestANewDocumentSavesTheEmptyText() {
  Rig rig;

  rig.model.OnEdited(rig.Text(""));
  rig.model.OnEdited(rig.Text("x"));

  Expect(rig.told == (std::vector<bool>{false, true}));
}

void TestASaveMovesWhatIsComparedWith() {
  Rig rig;
  rig.model.SetSaved(rig.Text("old"));
  rig.model.OnEdited(rig.Text("new"));

  rig.model.SetSaved(rig.Text("new"));
  rig.model.OnEdited(rig.Text("new"));
  rig.model.OnEdited(rig.Text("old"));

  Expect(rig.told == (std::vector<bool>{true, false, true}));
}

// Covers: text-editor R23: the model keeps the line ending of its document's
// file, LF until it is told.
void TestAModelKeepsItsFilesLineEnding() {
  Rig rig;
  Expect(rig.model.LineEnding() == Ending::kLf);

  rig.model.SetEnding(Ending::kCrLf);

  Expect(rig.model.LineEnding() == Ending::kCrLf);
}

}  // namespace

int main() {
  TestATextLikeTheSavedOneIsNotEdited();
  TestATextUnlikeTheSavedOneIsEdited();
  TestEditingBackToTheSavedTextIsNotEdited();
  TestANewDocumentSavesTheEmptyText();
  TestASaveMovesWhatIsComparedWith();
  TestAModelKeepsItsFilesLineEnding();
  return check_status();
}
