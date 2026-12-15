// Evaluating a formula (spreadsheet R5 to R9, Value rules). Postfix over a
// stack of at most 600 values, so no recursion per cell or per operator, and
// every step bounds-checked. Pure.
#ifndef SOLIBRE_SPREADSHEET_CORE_EVALUATOR_H_
#define SOLIBRE_SPREADSHEET_CORE_EVALUATOR_H_

#include "formula.h"
#include "value.h"

namespace solibre::spreadsheet {

/// What a formula reads cells through.
class CellReader {
 public:
  CellReader() = default;
  CellReader(const CellReader &) = delete;
  CellReader &operator=(const CellReader &) = delete;
  CellReader(CellReader &&) = delete;
  CellReader &operator=(CellReader &&) = delete;
  virtual ~CellReader() = default;

  /// The value of a cell by its index (`Address::Index`), its text alive for
  /// the evaluation.
  [[nodiscard]] virtual Value Read(int index) const = 0;
};

/// The value of `formula` over `reader`; an empty result is 0 (R9). A formula
/// that isn't well formed, which the parser never gives, is `#ERROR!`: a
/// stack that would pass 600 values or run short, a jump that doesn't go
/// forward within the formula, or a node naming what doesn't exist.
[[nodiscard]] Value Evaluate(const Formula &formula, const CellReader &reader);

}  // namespace solibre::spreadsheet

#endif  // SOLIBRE_SPREADSHEET_CORE_EVALUATOR_H_
