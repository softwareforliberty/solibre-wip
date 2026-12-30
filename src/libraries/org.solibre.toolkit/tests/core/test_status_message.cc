// Covers: toolkit-parts R20
//
// What a status bar shows: its text, a message in its place until it is
// cleared, replaced or its duration ends, and the text set meanwhile once the
// message goes, against a clock the test moves.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include "core/status_message.h"

#include <chrono>
#include <optional>
#include <string>

#include <solibre/toolkit/error.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "core/ports.h"
// jscpd:ignore-end

// The numbers are milliseconds.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (each test file names the names it uses)
using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::detail::StatusMessage;
using solibre::toolkit::detail::TimePoint;
using std::chrono::milliseconds;
// jscpd:ignore-end

constexpr TimePoint kStart{};

void TestTheTextShowsUntilAMessageTakesItsPlace() {
  StatusMessage status;
  status.SetText("12 items");
  Expect(status.Shown() == "12 items");
  Expect(status.Show("Copied", milliseconds{2000}, kStart).has_value());
  Expect(status.Shown() == "Copied");
}

void TestAMessageWithADurationEndsWhenItPasses() {
  StatusMessage status;
  status.SetText("12 items");
  Expect(status.Show("Copied", milliseconds{2000}, kStart).has_value());
  Expect(status.Deadline() == kStart + milliseconds{2000});
  Expect(!status.Expire(kStart + milliseconds{1999}));
  Expect(status.Shown() == "Copied");
  Expect(status.Expire(kStart + milliseconds{2000}));
  Expect(status.Shown() == "12 items");
  Expect(!status.Deadline().has_value());
  Expect(!status.Expire(kStart + milliseconds{5000}));
}

void TestAMessageWithNoDurationStaysUntilCleared() {
  StatusMessage status;
  status.SetText("12 items");
  Expect(status.Show("Working", std::nullopt, kStart).has_value());
  Expect(!status.Deadline().has_value());
  Expect(!status.Expire(kStart + std::chrono::hours{5}));
  Expect(status.Shown() == "Working");
  status.Clear();
  Expect(status.Shown() == "12 items");
}

void TestALaterMessageReplacesTheEarlierAndItsDuration() {
  StatusMessage status;
  Expect(status.Show("One", milliseconds{1000}, kStart).has_value());
  Expect(status.Show("Two", milliseconds{3000}, kStart + milliseconds{500})
             .has_value());
  Expect(!status.Expire(kStart + milliseconds{1000}));
  Expect(status.Shown() == "Two");
  Expect(status.Expire(kStart + milliseconds{3500}));
  Expect(status.Shown().empty());
}

void TestTheTextSetMeanwhileShowsOnceTheMessageGoes() {
  StatusMessage status;
  status.SetText("old");
  Expect(status.Show("Msg", milliseconds{1000}, kStart).has_value());
  status.SetText("new");
  Expect(status.Shown() == "Msg");
  Expect(status.Expire(kStart + milliseconds{1000}));
  Expect(status.Shown() == "new");
}

void TestClearingWithNoMessageChangesNothing() {
  StatusMessage status;
  status.SetText("text");
  status.Clear();
  Expect(status.Shown() == "text");
}

void TestADurationOutOfRangeShowsNothingNew() {
  StatusMessage status;
  status.SetText("text");
  Expect(status.Show("Msg", milliseconds{99}, kStart).error() ==
         Error::kOutOfRange);
  Expect(status.Show("Msg", milliseconds{3600001}, kStart).error() ==
         Error::kOutOfRange);
  Expect(status.Show("Msg", milliseconds{0}, kStart).error() ==
         Error::kOutOfRange);
  Expect(status.Shown() == "text");
  Expect(status.Show("Msg", milliseconds{100}, kStart).has_value());
  Expect(status.Show("Msg", milliseconds{3600000}, kStart).has_value());
}

// Covers: toolkit-polish R32
void TestItSaysWhetherAMessageShowsEvenWhenTheTextIsEmpty() {
  StatusMessage status;
  Expect(!status.HasMessage());
  Expect(status.Show("", milliseconds{2000}, kStart).has_value());
  Expect(status.HasMessage());
  Expect(status.Expire(kStart + milliseconds{2000}));
  Expect(!status.HasMessage());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestItSaysWhetherAMessageShowsEvenWhenTheTextIsEmpty();
  TestTheTextShowsUntilAMessageTakesItsPlace();
  TestAMessageWithADurationEndsWhenItPasses();
  TestAMessageWithNoDurationStaysUntilCleared();
  TestALaterMessageReplacesTheEarlierAndItsDuration();
  TestTheTextSetMeanwhileShowsOnceTheMessageGoes();
  TestClearingWithNoMessageChangesNothing();
  TestADurationOutOfRangeShowsNothingNew();
  return check_status();
}
