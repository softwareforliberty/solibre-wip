// Covers: toolkit-demo R51, R56, text-editor R12, R14, system-settings R15,
// spreadsheet R26, R52
//
// The public plain values: a length is `auto` or units, an offset is units or
// a percentage, a duration is a role or milliseconds.
#include <chrono>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/types.h"

// The numbers are arbitrary values of each type.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::AreaRefusal;
using solibre::toolkit::Duration;
using solibre::toolkit::Environment;
using solibre::toolkit::Error;
using solibre::toolkit::FileId;
using solibre::toolkit::Keyframe;
using solibre::toolkit::Length;
using solibre::toolkit::Metric;
using solibre::toolkit::Offset;
using solibre::toolkit::ReadFailure;
using solibre::toolkit::Refusal;
using solibre::toolkit::Size;

void TestALengthIsAutoOrUnits() {
  Expect(Length::Auto().is_auto);
  Expect(!Length::Units(40).is_auto);
  Expect(Length::Units(40).units == 40);
  Expect(Length::Units(40) == Length::Units(40));
  Expect(!(Length::Units(40) == Length::Units(41)));
  Expect(!(Length::Units(0) == Length::Auto()));
  Expect(Length{} == Length::Auto());
}

void TestAnOffsetIsUnitsOrAPercentage() {
  Expect(!Offset::Units(12.5).percent);
  Expect(Offset::Units(12.5).amount == 12.5);
  Expect(Offset::Percent(70).percent);
  Expect(Offset::Percent(70).amount == 70.0);
  Expect(!(Offset::Percent(70) == Offset::Units(70)));
  Expect(Offset{} == Offset::Units(0));
}

void TestADurationIsARoleOrMilliseconds() {
  const Duration role = Duration::Role("motion.fade");
  Expect(role.role == "motion.fade");
  const Duration time = Duration::Milliseconds(std::chrono::milliseconds{250});
  Expect(time.role.empty());
  Expect(time.time == std::chrono::milliseconds{250});
  Expect(!(role == time));
  Expect(time == Duration::Milliseconds(std::chrono::milliseconds{250}));
}

void TestAMetricIsARoleOrUnits() {
  const Metric role = Metric::Role("card.padding");
  Expect(role.role == "card.padding");
  Expect(Metric::Units(8).role.empty());
  Expect(Metric::Units(8).units == 8);
  Expect(!(role == Metric::Units(8)));
  Expect(Metric::Units(8) == Metric::Units(8));
}

void TestAKeyframeHoldsTheValueOfItsKind() {
  Expect(Keyframe::Opacity(128).kind == Keyframe::Kind::kOpacity);
  Expect(Keyframe::Opacity(128).opacity == 128);
  Expect(Keyframe::Colour("#ff0000").kind == Keyframe::Kind::kColour);
  Expect(Keyframe::Colour("#ff0000").colour == "#ff0000");
  const Keyframe position = Keyframe::At(Offset::Percent(70), Offset::Units(0));
  Expect(position.kind == Keyframe::Kind::kPosition);
  Expect(position.x == Offset::Percent(70));
  Expect(position.y == Offset::Units(0));
  Expect(position == Keyframe::At(Offset::Percent(70), Offset::Units(0)));
  Expect(!(position == Keyframe::Opacity(0)));
}

void TestASizeComparesBothSides() {
  Expect((Size{3, 4} == Size{3, 4}));
  Expect(!(Size{3, 4} == Size{4, 3}));
}

void TestTheConnectionErrorsAreTwoValuesOfTheErrorType() {
  Expect(Error::kNotConnected != Error::kAlreadyConnected);
}

void TestTheDocumentErrorsAreValuesOfTheErrorType() {
  Expect(Error::kTextInvalid != Error::kNoMemory);
  Expect(Error::kNoMemory != Error::kPathInvalid);
  Expect(Error::kPathInvalid != Error::kTextInvalid);
}

void TestAnAreaIsRefusedAsStaleOrForMemory() {
  Expect(AreaRefusal::kStale != AreaRefusal::kNoMemory);
}

void TestAnEnvironmentIsNotOpeningUntilTheWorkerSaysSo() {
  Expect(!Environment{}.opening);
}

void TestAnEnvironmentHasNoThemeRightUntilTheWorkerSaysSo() {
  Expect(!Environment{}.theme);
}

void TestAFileIdIsItsDeviceAndInode() {
  Expect(FileId{1, 2} == FileId{1, 2});
  Expect(!(FileId{1, 2} == FileId{1, 3}));
  Expect(!(FileId{1, 2} == FileId{2, 2}));
}

void TestAReadFailureIsAnErrorUnlessSaidOtherwise() {
  Expect(ReadFailure{}.kind == ReadFailure::Kind::kError);
  Expect(ReadFailure{}.error == 0);
  Expect(ReadFailure::Kind::kNotAFile != ReadFailure::Kind::kNoMemory);
}

void TestARefusalIsUnreadableTooBigOrNoMemory() {
  Expect(Refusal::kUnreadable != Refusal::kTooBig);
  Expect(Refusal::kTooBig != Refusal::kNoMemory);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestALengthIsAutoOrUnits();
  TestAnOffsetIsUnitsOrAPercentage();
  TestADurationIsARoleOrMilliseconds();
  TestAMetricIsARoleOrUnits();
  TestAKeyframeHoldsTheValueOfItsKind();
  TestASizeComparesBothSides();
  TestTheConnectionErrorsAreTwoValuesOfTheErrorType();
  TestTheDocumentErrorsAreValuesOfTheErrorType();
  TestAnAreaIsRefusedAsStaleOrForMemory();
  TestAnEnvironmentIsNotOpeningUntilTheWorkerSaysSo();
  TestAnEnvironmentHasNoThemeRightUntilTheWorkerSaysSo();
  TestAFileIdIsItsDeviceAndInode();
  TestAReadFailureIsAnErrorUnlessSaidOtherwise();
  TestARefusalIsUnreadableTooBigOrNoMemory();
  return check_status();
}
