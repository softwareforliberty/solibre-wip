// A libFuzzer harness over the formulas Spreadsheet reads (spreadsheet Q2, R3
// to R9): any bytes of at most 64 KiB, cut to a cell's 1,024, committed as the
// input of a cell that sits among others a formula may read, never crash or
// hang, leave a value that is one of the rules' kinds, and leave the sheet as
// it was once the cell is cleared. One sheet serves every run: a sheet's 26,000
// cells cost more to make than a formula costs to read.
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/toolkit/memory.h>

#include "core/address.h"
#include "core/csv.h"
#include "core/sheet.h"
#include "core/shown.h"
#include "core/value.h"

namespace {

namespace sheets = solibre::spreadsheet;

// The most bytes of a file the harness reads.
constexpr std::size_t kMostBytes = std::size_t{64} * 1024;

// The cell the formula goes in, and the cells it may read: a number, a text, a
// formula that reads the cell itself, and one far down the sheet.
constexpr sheets::Address kFormula{.row = 0, .column = 0};
constexpr sheets::Address kNumber{.row = 0, .column = 1};
constexpr sheets::Address kText{.row = 1, .column = 1};
constexpr sheets::Address kReadsFormula{.row = 2, .column = 1};
constexpr sheets::Address kFar{.row = 999, .column = 25};

// Ends the run when `holds` doesn't.
void Require(bool holds) {
  if (!holds) {
    std::abort();
  }
}

// Commits `input` to `at`.
void Commit(sheets::Sheet &sheet, sheets::Address at, std::string_view input) {
  Require(sheet.Commit(at, input).has_value());
}

// The sheet every run uses, with the cells a formula may read.
sheets::Sheet &Shared() {
  static sheets::Sheet sheet = [] {
    auto made = sheets::Sheet::Create(solibre::toolkit::HeapMemory());
    Require(made.has_value());
    Commit(*made, kNumber, "7");
    Commit(*made, kText, "word");
    Commit(*made, kReadsFormula, "=A1+1");
    Commit(*made, kFar, "3");
    return std::move(*made);
  }();
  return sheet;
}

// The cell shows what a value of its kind does (R2, R14).
void RequireShownIsSound(const sheets::Sheet &sheet, sheets::Address at) {
  const sheets::Shown shown = sheet.ShownAt(at);
  Require(shown.size <= sheets::kMostShownBytes);
  const sheets::Value value = sheet.ValueAt(at);
  switch (value.kind) {
    case sheets::ValueKind::kEmpty:
      Require(shown.size == 0);
      break;
    case sheets::ValueKind::kNumber:
      Require(shown.size != 0);
      break;
    case sheets::ValueKind::kText:
      break;
    case sheets::ValueKind::kError:
      Require(shown.text() == sheets::ErrorText(value.error));
      break;
  }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data,
                                      std::size_t size) {
  if (size > kMostBytes) {
    return 0;
  }
  // The bytes are a cell's text, which the sheet takes as a view of chars.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const std::string_view bytes(reinterpret_cast<const char *>(data), size);
  sheets::Sheet &sheet = Shared();
  // A formula, whatever follows its `=`, cut to a cell's input.
  const std::string input =
      "=" + std::string(bytes.substr(0, sheets::kMostInputBytes - 1));
  Commit(sheet, kFormula, input);
  Require(sheet.Input(kFormula) == input);
  RequireShownIsSound(sheet, kFormula);
  RequireShownIsSound(sheet, kReadsFormula);
  // The same input again changes nothing; the formula then gone, the cell that
  // read it reads an empty one.
  Commit(sheet, kFormula, input);
  Require(sheet.Clear(kFormula).has_value());
  Require(sheet.ValueAt(kFormula).kind == sheets::ValueKind::kEmpty);
  Require(sheet.ValueAt(kReadsFormula).kind == sheets::ValueKind::kNumber);
  Require(sheet.ValueAt(kReadsFormula).number == 1);
  return 0;
}
