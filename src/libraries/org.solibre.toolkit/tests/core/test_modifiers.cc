// Covers: toolkit-parts R3
//
// The set of held modifier keys: the worker's four bits, one for each key,
// and nothing else.
#include "solibre/toolkit/modifiers.h"

#include <cstdint>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

namespace {

using solibre::testing::Expect;
using solibre::toolkit::Modifier;
using solibre::toolkit::Modifiers;

void TestNoneHoldsNothing() {
  const Modifiers none = Modifiers::None();
  Expect(none.IsNone());
  Expect(!none.Has(Modifier::kSuper));
  Expect(!none.Has(Modifier::kShift));
  Expect(!none.Has(Modifier::kAlt));
  Expect(!none.Has(Modifier::kCtrl));
  Expect(!none.HasCommand());
}

void TestBitsAreSuperShiftAltCtrlInOrder() {
  constexpr std::uint8_t kSuperAndAlt = 1 | 4;
  const Modifiers held = Modifiers::FromBits(kSuperAndAlt);
  Expect(held.Has(Modifier::kSuper));
  Expect(!held.Has(Modifier::kShift));
  Expect(held.Has(Modifier::kAlt));
  Expect(!held.Has(Modifier::kCtrl));
  Expect(held == Modifiers::None().With(Modifier::kSuper).With(Modifier::kAlt));
}

void TestABitBeyondTheFourIsDropped() {
  constexpr std::uint8_t kStray = 0xF0;
  Expect(Modifiers::FromBits(kStray) == Modifiers::None());
}

void TestShiftAloneIsNotACommand() {
  const Modifiers shifted = Modifiers::None().With(Modifier::kShift);
  Expect(!shifted.HasCommand());
  Expect(shifted.With(Modifier::kCtrl).HasCommand());
  Expect(Modifiers::None().With(Modifier::kSuper).HasCommand());
  Expect(Modifiers::None().With(Modifier::kAlt).HasCommand());
}

}  // namespace

int main() {
  TestNoneHoldsNothing();
  TestBitsAreSuperShiftAltCtrlInOrder();
  TestABitBeyondTheFourIsDropped();
  TestShiftAloneIsNotACommand();
  return check_status();
}
