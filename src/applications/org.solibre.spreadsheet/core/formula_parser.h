// The formula grammar (spreadsheet R3, R4, Interfaces' Formula grammar). Pure.
#ifndef SOLIBRE_SPREADSHEET_CORE_FORMULA_PARSER_H_
#define SOLIBRE_SPREADSHEET_CORE_FORMULA_PARSER_H_

#include <expected>
#include <string_view>

#include <solibre/toolkit/memory.h>

#include "formula.h"

namespace solibre::spreadsheet {

/// Why a formula wasn't built: `kSyntax` is the value `#ERROR!`.
enum class ParseFailure { kSyntax, kNoMemory };

/// How deep brackets and calls may nest (R3).
inline constexpr int kMaxNesting = 64;
/// The most values the evaluator's stack holds; a formula needing more is
/// `kSyntax`.
inline constexpr int kMaxStack = 600;
/// The most arguments of an aggregate.
inline constexpr int kMaxArguments = 30;

/// Parses `input`, which starts with `=`, into postfix nodes. A reference or
/// name outside the grammar's meaning, such as `AA1` or `total`, parses to an
/// error node (`#REF!`, `#NAME?`); only a text that isn't the grammar, nests
/// too deep, or calls a function with a wrong count of arguments fails. The
/// parser recurses only through brackets and calls.
[[nodiscard]] std::expected<Formula, ParseFailure> ParseFormula(
    std::string_view input, toolkit::MemoryPort &memory);

}  // namespace solibre::spreadsheet

#endif  // SOLIBRE_SPREADSHEET_CORE_FORMULA_PARSER_H_
