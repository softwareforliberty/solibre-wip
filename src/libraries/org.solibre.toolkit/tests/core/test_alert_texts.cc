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

using solibre::testing::Expect;
using solibre::toolkit::detail::AlertButton;
using solibre::toolkit::detail::AlertButtons;
using solibre::toolkit::detail::AlertCancel;
using solibre::toolkit::detail::AlertKind;
using solibre::toolkit::detail::AlertText;
using solibre::toolkit::detail::AlertWords;
using solibre::toolkit::detail::ButtonText;

const AlertWords kWords{" isn't text.", " is big."};
const std::string kOpen = "\xE2\x80\x9C";
const std::string kClose = "\xE2\x80\x9D";

void TestEachAlertQuotesTheNameAndAppsWordTwo() {
  Expect(AlertText(AlertKind::kNotAFile, "a", 0, kWords) ==
         kOpen + "a" + kClose + " can't be opened because it isn't a file.");
  Expect(AlertText(AlertKind::kNotText, "a", 0, kWords) ==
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
  Expect(AlertCancel(AlertKind::kSaveChanges) == 1);
  Expect(AlertCancel(AlertKind::kReplace) == 0);
  Expect(AlertCancel(AlertKind::kTooBig) == 0);
  Expect(ButtonText(AlertButton::kDontSave) == "Don't Save");
  Expect(ButtonText(AlertButton::kOk) == "OK");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestEachAlertQuotesTheNameAndAppsWordTwo();
  TestTheSystemsErrorEndsTheFailureAlerts();
  TestTheButtonsEndWithTheDefaultAndCancelEscapes();
  return check_status();
}
