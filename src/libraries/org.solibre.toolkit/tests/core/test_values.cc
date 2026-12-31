// Covers: toolkit-demo R51, R56
//
// The typed values of the toolkit's calls as the app interface takes them: each
// one checked against its range before anything changes, and written as the
// text the worker parses, so the toolkit never sends what the worker rejects.
#include "core/values.h"

#include <chrono>
#include <limits>
#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "protocol/app.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/types.h"

// The numbers are the app interface's ranges and arbitrary values in them.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Duration;
// jscpd:ignore-start (each file names the symbols it uses)
using solibre::toolkit::Easing;
using solibre::toolkit::Error;
using solibre::toolkit::Keyframe;
using solibre::toolkit::Length;
using solibre::toolkit::Metric;
using solibre::toolkit::Offset;
using solibre::toolkit::Property;
// jscpd:ignore-end
using solibre::toolkit::detail::Checked;
using solibre::toolkit::detail::DurationWire;
using solibre::toolkit::detail::KeyframeWire;
using solibre::toolkit::detail::kGrowBounds;
using solibre::toolkit::detail::kOpacityBounds;
using solibre::toolkit::detail::LabelFor;
using solibre::toolkit::detail::LengthWire;
using solibre::toolkit::detail::MetricWire;
using solibre::toolkit::detail::NameWire;
using solibre::toolkit::detail::OffsetWire;
using solibre::toolkit::detail::ToWire;
using std::chrono::milliseconds;

// Covers: toolkit-demo R56: each field is kept to its own range, which the
// caller names.
void TestAnIntegerIsKeptToTheRangeOfItsField() {
  Expect(Checked(app::kItemX, 0).value() == 0);
  // Covers: canvas-slider R24: a place and a size go to 32,768.
  Expect(Checked(app::kItemX, 32768).value() == 32768);
  Expect(Checked(app::kItemX, 32769).error() == Error::kOutOfRange);
  Expect(Checked(app::kItemX, -1).error() == Error::kOutOfRange);
  Expect(Checked(app::kItemY, 32768).value() == 32768);
  Expect(!Checked(app::kItemMinWidth, 32769));
  Expect(Checked(kGrowBounds, 1000).value() == 1000);
  Expect(!Checked(kGrowBounds, 1001));
  Expect(!Checked(app::kItemShrink, 1001));
  Expect(Checked(kOpacityBounds, 255).value() == 255);
  Expect(!Checked(kOpacityBounds, 256));
  Expect(Checked(app::kContainerBorderWidth, 64).value() == 64);
  Expect(!Checked(app::kContainerBorderWidth, 65));
  Expect(Checked(app::kSetTextMaxLines, 0).value() == 0);
  Expect(!Checked(app::kSetTextMaxLines, 1001));
  Expect(Checked(app::kSetFieldMaxLength, 1).value() == 1);
  Expect(!Checked(app::kSetFieldMaxLength, 0));
  Expect(!Checked(app::kSetFieldMaxLength, 1025));
  Expect(Checked(app::kSetListRowHeight, 1024).value() == 1024);
  Expect(!Checked(app::kSetListRowHeight, 0));
  Expect(Checked(app::kSetListRows, 1000000).value() == 1000000);
  Expect(!Checked(app::kSetListRows, 1000001));
  Expect(Checked(app::kAnimateRepeat, 1000).value() == 1000);
  Expect(!Checked(app::kAnimateRepeat, -1));
}

void TestALengthIsAutoOrUnitsInTheRangeOfItsField() {
  Expect(LengthWire(Length::Auto(), app::kItemWidth).value() == -1);
  Expect(LengthWire(Length::Units(0), app::kItemWidth).value() == 0);
  Expect(LengthWire(Length::Units(32768), app::kItemHeight).value() == 32768);
  Expect(LengthWire(Length::Units(32769), app::kItemMaxWidth).error() ==
         Error::kOutOfRange);
  Expect(LengthWire(Length::Units(-5), app::kItemMaxHeight).error() ==
         Error::kOutOfRange);
  // -1 is the field's own minimum, which the wire reads as `auto`.
  Expect(LengthWire(Length::Units(-1), app::kItemWidth).error() ==
         Error::kOutOfRange);
  Expect(LengthWire(Length::Units(-1), app::kItemMaxWidth).error() ==
         Error::kOutOfRange);
}

void TestAnOffsetIsWrittenAsADecimalOrAPercentage() {
  Expect(OffsetWire(Offset::Units(12.5)).value() == "12.5");
  Expect(OffsetWire(Offset::Units(-3)).value() == "-3");
  Expect(OffsetWire(Offset::Units(0)).value() == "0");
  Expect(OffsetWire(Offset::Percent(70)).value() == "70%");
  Expect(OffsetWire(Offset::Percent(-100)).value() == "-100%");
  Expect(OffsetWire(Offset::Units(8192)).value() == "8192");
  Expect(OffsetWire(Offset::Units(8193)).error() == Error::kOutOfRange);
  Expect(OffsetWire(Offset::Percent(101)).error() == Error::kOutOfRange);
  Expect(!OffsetWire(Offset::Units(1e300)));
  Expect(!OffsetWire(Offset::Units(std::numeric_limits<double>::quiet_NaN())));
}

void TestAMetricIsARoleOrUnitsInRange() {
  Expect(MetricWire(Metric::Role("card.padding")).value() == "card.padding");
  Expect(MetricWire(Metric::Units(8)).value() == "8");
  Expect(MetricWire(Metric::Units(0)).value() == "0");
  Expect(MetricWire(Metric::Units(1000)).value() == "1000");
  Expect(MetricWire(Metric::Units(1001)).error() == Error::kOutOfRange);
  Expect(MetricWire(Metric::Units(-1)).error() == Error::kOutOfRange);
  Expect(!MetricWire(Metric::Role(std::string(65, 'a'))));
  Expect(MetricWire(Metric::Role(std::string(64, 'a'))).has_value());
}

void TestADurationIsARoleOrMillisecondsInRange() {
  Expect(DurationWire(Duration::Role("motion.fade")).value() == "motion.fade");
  Expect(DurationWire(Duration::Milliseconds(milliseconds{250})).value() ==
         "250");
  Expect(DurationWire(Duration::Milliseconds(milliseconds{0})).value() == "0");
  Expect(DurationWire(Duration::Milliseconds(milliseconds{10000})).has_value());
  Expect(DurationWire(Duration::Milliseconds(milliseconds{10001})).error() ==
         Error::kOutOfRange);
  Expect(!DurationWire(Duration::Milliseconds(milliseconds{-1})));
  Expect(!DurationWire(Duration::Role(std::string(65, 'a'))));
}

void TestANameIsAtMost64Bytes() {
  Expect(NameWire("card.fill").value() == "card.fill");
  Expect(NameWire("").value().empty());
  Expect(NameWire(std::string(64, 'a')).has_value());
  Expect(NameWire(std::string(65, 'a')).error() == Error::kOutOfRange);
}

void TestAKeyframeIsWrittenForTheProperty() {
  Expect(KeyframeWire(Property::kOpacity, Keyframe::Opacity(128)).value() ==
         "128");
  Expect(!KeyframeWire(Property::kOpacity, Keyframe::Opacity(256)));
  Expect(KeyframeWire(Property::kFill, Keyframe::Colour("#ff0000")).value() ==
         "#ff0000");
  Expect(KeyframeWire(Property::kBorder, Keyframe::Colour("card.fill"))
             .has_value());
  Expect(KeyframeWire(Property::kColour, Keyframe::Colour("text.body"))
             .has_value());
  Expect(
      !KeyframeWire(Property::kFill, Keyframe::Colour(std::string(65, 'a'))));
  Expect(KeyframeWire(Property::kOffset,
                      Keyframe::At(Offset::Percent(70), Offset::Units(0)))
             .value() == "70% 0");
  Expect(KeyframeWire(Property::kOffset,
                      Keyframe::At(Offset::Units(-4), Offset::Percent(50)))
             .value() == "-4 50%");
  Expect(!KeyframeWire(Property::kOffset,
                       Keyframe::At(Offset::Units(9000), Offset::Units(0))));
}

void TestAKeyframeOfTheWrongKindForItsPropertyIsRefused() {
  Expect(KeyframeWire(Property::kOpacity, Keyframe::Colour("#fff")).error() ==
         Error::kOutOfRange);
  Expect(!KeyframeWire(Property::kFill, Keyframe::Opacity(1)));
  Expect(!KeyframeWire(Property::kOffset, Keyframe::Opacity(1)));
  Expect(!KeyframeWire(Property::kColour,
                       Keyframe::At(Offset::Units(0), Offset::Units(0))));
}

void TestALabelIsTheTextCutAtACodePointWithin256Bytes() {
  Expect(LabelFor("Count") == "Count");
  Expect(LabelFor("").empty());
  Expect(LabelFor(std::string(256, 'a')).size() == 256);
  Expect(LabelFor(std::string(300, 'a')).size() == 256);
  // Two-byte code points: 128 of them fit, and a cut never splits one.
  std::string accents;
  for (int i = 0; i < 200; ++i) {
    accents += "\xC3\xA9";
  }
  const std::string cut = LabelFor(accents);
  Expect(cut.size() == 256);
  std::string odd = "a";
  for (int i = 0; i < 200; ++i) {
    odd += "\xC3\xA9";
  }
  Expect(LabelFor(odd).size() == 255);
}

void TestEachEnumIsMappedToTheInterfaceValueOfTheSameName() {
  using solibre::toolkit::Align;
  using solibre::toolkit::AlignSelf;
  using solibre::toolkit::Justify;
  using solibre::toolkit::Overflow;
  using solibre::toolkit::TextAlign;
  using solibre::toolkit::Wrap;
  Expect(ToWire(Justify::kStart) == app::Justify::kStart);
  Expect(ToWire(Justify::kCentre) == app::Justify::kCentre);
  Expect(ToWire(Justify::kEnd) == app::Justify::kEnd);
  Expect(ToWire(Justify::kSpaceBetween) == app::Justify::kSpaceBetween);
  Expect(ToWire(Align::kStart) == app::Align::kStart);
  Expect(ToWire(Align::kCentre) == app::Align::kCentre);
  Expect(ToWire(Align::kEnd) == app::Align::kEnd);
  Expect(ToWire(Align::kStretch) == app::Align::kStretch);
  Expect(ToWire(AlignSelf::kAuto) == app::AlignSelf::kAuto);
  Expect(ToWire(AlignSelf::kStart) == app::AlignSelf::kStart);
  Expect(ToWire(AlignSelf::kCentre) == app::AlignSelf::kCentre);
  Expect(ToWire(AlignSelf::kEnd) == app::AlignSelf::kEnd);
  Expect(ToWire(AlignSelf::kStretch) == app::AlignSelf::kStretch);
  Expect(ToWire(TextAlign::kStart) == app::TextAlign::kStart);
  Expect(ToWire(TextAlign::kCentre) == app::TextAlign::kCentre);
  Expect(ToWire(TextAlign::kEnd) == app::TextAlign::kEnd);
  Expect(ToWire(Wrap::kNone) == app::TextWrap::kNone);
  Expect(ToWire(Wrap::kWords) == app::TextWrap::kWords);
  Expect(ToWire(Overflow::kClip) == app::Overflow::kClip);
  Expect(ToWire(Overflow::kEllipsis) == app::Overflow::kEllipsis);
  Expect(ToWire(Easing::kLinear) == app::Easing::kLinear);
  Expect(ToWire(Easing::kEaseIn) == app::Easing::kEaseIn);
  Expect(ToWire(Easing::kEaseOut) == app::Easing::kEaseOut);
  Expect(ToWire(Easing::kEaseInOut) == app::Easing::kEaseInOut);
  Expect(ToWire(Property::kFill) == app::Property::kFill);
  Expect(ToWire(Property::kBorder) == app::Property::kBorder);
  Expect(ToWire(Property::kColour) == app::Property::kColour);
  Expect(ToWire(Property::kOpacity) == app::Property::kOpacity);
  Expect(ToWire(Property::kOffset) == app::Property::kOffset);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAnIntegerIsKeptToTheRangeOfItsField();
  TestALengthIsAutoOrUnitsInTheRangeOfItsField();
  TestAnOffsetIsWrittenAsADecimalOrAPercentage();
  TestAMetricIsARoleOrUnitsInRange();
  TestADurationIsARoleOrMillisecondsInRange();
  TestANameIsAtMost64Bytes();
  TestAKeyframeIsWrittenForTheProperty();
  TestAKeyframeOfTheWrongKindForItsPropertyIsRefused();
  TestALabelIsTheTextCutAtACodePointWithin256Bytes();
  TestEachEnumIsMappedToTheInterfaceValueOfTheSameName();
  return check_status();
}
