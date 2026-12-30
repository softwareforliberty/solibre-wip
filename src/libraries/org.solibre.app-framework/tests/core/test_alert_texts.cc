// Covers: spreadsheet R51
//
// What each alert says and offers, and which button escapes it.
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "core/alert_texts.h"
#include "core/document_state.h"

// The numbers are errno values.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::appframework::detail::AlertButton;
using solibre::appframework::detail::AlertButtons;
using solibre::appframework::detail::AlertKind;
using solibre::appframework::detail::AlertText;
using solibre::appframework::detail::AlertWords;
using solibre::appframework::detail::ButtonText;
using solibre::appframework::detail::kChangedEdited;
using solibre::appframework::detail::kChangedUndoable;
using solibre::testing::Expect;

const AlertWords kWords{.unreadable = " isn't text.", .too_big = " is big."};
const std::string kOpen = "\xE2\x80\x9C";
const std::string kClose = "\xE2\x80\x9D";

void TestEachAlertQuotesTheNameAndAppsWordTwo() {
  Expect(AlertText(AlertKind::kNotAFile, "a", 0, kWords) ==
         kOpen + "a" + kClose + " can't be opened because it isn't a file.");
  Expect(AlertText(AlertKind::kUnreadable, "a", 0, kWords) ==
         kOpen + "a" + kClose + " isn't text.");
  Expect(AlertText(AlertKind::kTooBig, "a", 0, kWords) ==
         kOpen + "a" + kClose + " is big.");
  Expect(AlertText(AlertKind::kSaveChanges, "a", 0, kWords) ==
         "Save changes to " + kOpen + "a" + kClose + "?");
  Expect(AlertText(AlertKind::kReplace, "a", 0, kWords) ==
         kOpen + "a" + kClose + " already exists. Replace it?");
}

void TestTheSystemsErrorEndsTheFailureAlerts() {
  Expect(AlertText(AlertKind::kSaveFailed, "a", 28, kWords)
             .starts_with(kOpen + "a" + kClose + " couldn't be saved: "));
  Expect(AlertText(AlertKind::kOpenFailed, "a", 13, kWords)
             .starts_with(kOpen + "a" + kClose + " can't be opened: "));
}

void TestTheButtonsEndWithTheDefaultAndCancelEscapes() {
  Expect(AlertButtons(AlertKind::kSaveChanges) ==
         (std::vector<AlertButton>{AlertButton::kDontSave, AlertButton::kCancel,
                                   AlertButton::kSave}));
  Expect(
      AlertButtons(AlertKind::kReplace) ==
      (std::vector<AlertButton>{AlertButton::kCancel, AlertButton::kReplace}));
  Expect(AlertButtons(AlertKind::kNoMemory) ==
         (std::vector<AlertButton>{AlertButton::kOk}));
  Expect(ButtonText(AlertButton::kDontSave) == "Don't Save");
  Expect(ButtonText(AlertButton::kOk) == "OK");
}

// Covers: file-tracking R14, R34
const std::string kChangedText =
    kOpen + "a" + kClose +
    " was modified elsewhere and has diverged from this version. Reload it?";

void TestTheChangedAlertOfAnUneditedUndoableDocumentSaysNothingMore() {
  Expect(AlertText(AlertKind::kChanged, "a", 0, kWords, kChangedUndoable) ==
         kChangedText);
}

void TestTheChangedAlertOfAnEditedUndoableDocumentSaysTheReloadCanBeUndone() {
  Expect(AlertText(AlertKind::kChanged, "a", 0, kWords,
                   kChangedEdited | kChangedUndoable) ==
         kChangedText + " You can undo the reload.");
}

void TestTheChangedAlertOfAnUneditedDocumentWithNoUndoSaysSo() {
  Expect(AlertText(AlertKind::kChanged, "a", 0, kWords, 0) ==
         kChangedText + " The reload can't be undone.");
}

void TestTheChangedAlertOfAnEditedDocumentWithNoUndoWarnsOfTheLoss() {
  Expect(AlertText(AlertKind::kChanged, "a", 0, kWords, kChangedEdited) ==
         kChangedText +
             " Reloading discards your changes and can't be undone.");
}

void TestTheChangedAlertOffersKeepAsIsThenReload() {
  Expect(
      AlertButtons(AlertKind::kChanged) ==
      (std::vector<AlertButton>{AlertButton::kKeepAsIs, AlertButton::kReload}));
  Expect(ButtonText(AlertButton::kKeepAsIs) == "Keep As-Is");
  Expect(ButtonText(AlertButton::kReload) == "Reload");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheChangedAlertOfAnUneditedUndoableDocumentSaysNothingMore();
  TestTheChangedAlertOfAnEditedUndoableDocumentSaysTheReloadCanBeUndone();
  TestTheChangedAlertOfAnUneditedDocumentWithNoUndoSaysSo();
  TestTheChangedAlertOfAnEditedDocumentWithNoUndoWarnsOfTheLoss();
  TestTheChangedAlertOffersKeepAsIsThenReload();
  TestEachAlertQuotesTheNameAndAppsWordTwo();
  TestTheSystemsErrorEndsTheFailureAlerts();
  TestTheButtonsEndWithTheDefaultAndCancelEscapes();
  return check_status();
}
