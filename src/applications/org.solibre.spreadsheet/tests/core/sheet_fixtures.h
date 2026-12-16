// Shared by Spreadsheet's core tests: a sheet to type into and look at.
#ifndef SOLIBRE_SPREADSHEET_TESTS_CORE_SHEET_FIXTURES_H_
#define SOLIBRE_SPREADSHEET_TESTS_CORE_SHEET_FIXTURES_H_

#include <cmath>
#include <string>
#include <string_view>
#include <vector>

#include <solibre/toolkit/memory.h>

#include "core/address.h"
#include "core/sheet.h"
#include "core/value.h"

// Test fixtures: plain helpers over the heap, named as the standard ones are.
// NOLINTBEGIN(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory,misc-non-private-member-variables-in-classes,readability-identifier-naming,modernize-use-nodiscard,bugprone-unchecked-optional-access,google-runtime-int)
namespace solibre::spreadsheet::testing {

inline Address At(std::string_view text) { return *ParseAddress(text); }

/// A sheet on the heap with a typing shorthand.
class Typed {
 public:
  Typed() : sheet_(*Sheet::Create(toolkit::HeapMemory())) {}

  /// Commits `input` to the cell and says which cells it evaluated, as their
  /// addresses.
  std::vector<std::string> Put(std::string_view address,
                               std::string_view input) {
    return Names(sheet_.Commit(At(address), input)->evaluated);
  }

  static std::vector<std::string> Names(
      const toolkit::FallibleVector<Address> &cells) {
    std::vector<std::string> names;
    for (const Address address : cells.view()) {
      names.push_back(AddressText(address));
    }
    return names;
  }

  /// The cell's number, or NaN when its value isn't one.
  double Num(std::string_view address) const {
    const Value value = sheet_.ValueAt(At(address));
    return value.kind == ValueKind::kNumber ? value.number : std::nan("");
  }
  /// The cell's text, or `<not text>`.
  std::string Str(std::string_view address) const {
    const Value value = sheet_.ValueAt(At(address));
    return value.kind == ValueKind::kText ? std::string(value.text)
                                          : "<not text>";
  }
  bool IsError(std::string_view address, ErrorCode code) const {
    const Value value = sheet_.ValueAt(At(address));
    return value.IsError() && value.error == code;
  }
  bool IsEmpty(std::string_view address) const {
    return sheet_.ValueAt(At(address)).kind == ValueKind::kEmpty;
  }

  Sheet &sheet() { return sheet_; }
  const Sheet &sheet() const { return sheet_; }

 private:
  Sheet sheet_;
};

}  // namespace solibre::spreadsheet::testing
// NOLINTEND(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory,misc-non-private-member-variables-in-classes,readability-identifier-naming,modernize-use-nodiscard,bugprone-unchecked-optional-access,google-runtime-int)

#endif  // SOLIBRE_SPREADSHEET_TESTS_CORE_SHEET_FIXTURES_H_
