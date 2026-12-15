#include "value.h"

#include <string_view>

#include "number_syntax.h"

namespace solibre::spreadsheet {

InputKind Classify(std::string_view input) {
  if (input.empty()) {
    return InputKind::kEmpty;
  }
  if (input.front() == '=') {
    return InputKind::kFormula;
  }
  return ParseNumber(input).has_value() ? InputKind::kNumber : InputKind::kText;
}

}  // namespace solibre::spreadsheet
