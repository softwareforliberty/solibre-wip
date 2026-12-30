#include "formula_parser.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string_view>
#include <utility>

#include <solibre/memory/memory.h>

#include "address.h"
#include "formula.h"
#include "number_syntax.h"
#include "value.h"

// Indices are in range by construction, and the tests run the bounds. The
// grammar recurses only through brackets and calls, 64 deep (R3).
// NOLINTBEGIN(cppcoreguidelines-pro-bounds-constant-array-index,misc-no-recursion)
namespace solibre::spreadsheet {

namespace {

constexpr char kCaseBit = 'a' - 'A';

bool IsLetter(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

bool IsDigit(char c) { return c >= '0' && c <= '9'; }

char Upper(char c) {
  return c >= 'a' && c <= 'z' ? static_cast<char>(c - kCaseBit) : c;
}

bool NameIs(std::string_view name, std::string_view upper) {
  return std::ranges::equal(name, upper, {}, Upper);
}

struct Aggregate {
  std::string_view name;
  Function function;
};

constexpr std::array<Aggregate, 5> kAggregates = {{
    {.name = "SUM", .function = Function::kSum},
    {.name = "AVERAGE", .function = Function::kAverage},
    {.name = "MIN", .function = Function::kMin},
    {.name = "MAX", .function = Function::kMax},
    {.name = "COUNT", .function = Function::kCount},
}};

std::optional<Function> AggregateNamed(std::string_view name) {
  for (const Aggregate &aggregate : kAggregates) {
    if (NameIs(name, aggregate.name)) {
      return aggregate.function;
    }
  }
  return std::nullopt;
}

// One reference as written: its letters and digits, and the cell it names when
// it is inside the sheet.
struct Reference {
  std::optional<Address> cell;
};

// A recursive descent over the text that emits postfix nodes. It recurses only
// through brackets and calls (R3); a chain of operators, and of unary minus
// signs, is a loop.
class Parser {
 public:
  Parser(std::string_view text, Formula &formula)
      : text_(text), formula_(&formula) {}

  // Runs the grammar over what follows the `=`; the failure when it doesn't
  // parse.
  std::optional<ParseFailure> Run() {
    if (!Compare() || !AtEnd()) {
      return failure_.value_or(ParseFailure::kSyntax);
    }
    return std::nullopt;
  }

 private:
  // How a call's argument was written, which decides how an aggregate reads
  // it.
  struct Argument {
    std::size_t first_node;
    bool starts_with_letter;
  };

  bool AtEnd() {
    SkipSpaces();
    return pos_ == text_.size();
  }
  void SkipSpaces() {
    while (pos_ < text_.size() && text_[pos_] == ' ') {
      ++pos_;
    }
  }
  bool Accept(char c) {
    SkipSpaces();
    if (pos_ < text_.size() && text_[pos_] == c) {
      ++pos_;
      return true;
    }
    return false;
  }
  [[nodiscard]] char Next() const {
    return pos_ < text_.size() ? text_[pos_] : '\0';
  }
  [[nodiscard]] char After() const {
    return pos_ + 1 < text_.size() ? text_[pos_ + 1] : '\0';
  }

  bool Fail(ParseFailure why) {
    if (!failure_.has_value()) {
      failure_ = why;
    }
    return false;
  }

  // Appends a node. `pops` values leave the evaluation stack and `pushes`
  // come onto it, which is how its greatest depth is known.
  bool Emit(Op op, int pops, int pushes, std::uint32_t a = 0,
            std::uint32_t b = 0, double number = 0) {
    if (!formula_->mutable_nodes().PushBack(
            Node{.op = op, .a = a, .b = b, .number = number})) {
      return Fail(ParseFailure::kNoMemory);
    }
    depth_ += pushes - pops;
    greatest_depth_ = std::max(greatest_depth_, depth_);
    return greatest_depth_ <= kMaxStack || Fail(ParseFailure::kSyntax);
  }
  bool EmitError(ErrorCode code) {
    return Emit(Op::kError, 0, 1, static_cast<std::uint32_t>(code));
  }
  bool Read(const CellBox &box) {
    return formula_->mutable_reads().PushBack(box) ||
           Fail(ParseFailure::kNoMemory);
  }

  // compare = sum { ("=" | "<>" | "<" | ">" | "<=" | ">=") sum }
  bool Compare() {
    if (!Sum()) {
      return false;
    }
    for (;;) {
      SkipSpaces();
      const std::optional<std::pair<Op, std::size_t>> found = ComparisonHere();
      if (!found.has_value()) {
        return true;
      }
      pos_ += found->second;
      if (!Sum() || !Emit(found->first, 2, 1)) {
        return false;
      }
    }
  }

  [[nodiscard]] std::optional<std::pair<Op, std::size_t>> ComparisonHere()
      const {
    const char c = Next();
    const char next = After();
    if (c == '=') {
      return std::pair{Op::kEq, 1};
    }
    if (c == '<') {
      if (next == '>') {
        return std::pair{Op::kNe, 2};
      }
      return next == '=' ? std::pair{Op::kLe, 2} : std::pair{Op::kLt, 1};
    }
    if (c == '>') {
      return next == '=' ? std::pair{Op::kGe, 2} : std::pair{Op::kGt, 1};
    }
    return std::nullopt;
  }

  // sum = product { ("+" | "-") product }
  bool Sum() {
    if (!Product()) {
      return false;
    }
    for (;;) {
      SkipSpaces();
      const char c = Next();
      if (c != '+' && c != '-') {
        return true;
      }
      ++pos_;
      if (!Product() || !Emit(c == '+' ? Op::kAdd : Op::kSub, 2, 1)) {
        return false;
      }
    }
  }

  // product = power { ('*' or '/') power }
  bool Product() {
    if (!Power()) {
      return false;
    }
    for (;;) {
      SkipSpaces();
      const char c = Next();
      if (c != '*' && c != '/') {
        return true;
      }
      ++pos_;
      if (!Power() || !Emit(c == '*' ? Op::kMul : Op::kDiv, 2, 1)) {
        return false;
      }
    }
  }

  // power = unary { "^" unary }, left to right.
  bool Power() {
    if (!Unary()) {
      return false;
    }
    while (Accept('^')) {
      if (!Unary() || !Emit(Op::kPow, 2, 1)) {
        return false;
      }
    }
    return true;
  }

  // unary = "-" unary | primary. The minus signs are counted, then applied
  // after the primary, so a run of them is a loop and not a recursion, with no
  // bound. Negating twice gives the number back, and the first coerces, so a
  // run is one negation when odd and two when even and not empty: the same
  // value as one per sign.
  bool Unary() {
    int negations = 0;
    while (Accept('-')) {
      ++negations;
    }
    if (!Primary()) {
      return false;
    }
    const int applied = negations == 0 ? 0 : 2 - (negations % 2);
    for (int i = 0; i < applied; ++i) {
      if (!Emit(Op::kNegate, 1, 1)) {
        return false;
      }
    }
    return true;
  }

  bool Primary() {
    SkipSpaces();
    const char c = Next();
    if (c == '(') {
      return Bracket();
    }
    if (c == '"') {
      return String();
    }
    if (IsDigit(c) || (c == '.' && IsDigit(After()))) {
      return NumberLiteral();
    }
    return IsLetter(c) && Name();
  }

  bool Nest() {
    return ++nesting_ <= kMaxNesting || Fail(ParseFailure::kSyntax);
  }

  bool Bracket() {
    if (!Nest()) {
      return false;
    }
    ++pos_;
    if (!Compare() || !Accept(')')) {
      return false;
    }
    --nesting_;
    return true;
  }

  bool String() {
    ++pos_;
    const std::size_t start = formula_->pool().size();
    for (;;) {
      if (pos_ >= text_.size()) {
        return false;
      }
      if (text_[pos_] == '"' && After() != '"') {
        ++pos_;
        break;
      }
      const bool doubled = text_[pos_] == '"';
      if (!formula_->mutable_pool().Append(text_.substr(pos_, 1))) {
        return Fail(ParseFailure::kNoMemory);
      }
      pos_ += doubled ? 2 : 1;
    }
    return Emit(Op::kString, 0, 1, static_cast<std::uint32_t>(start),
                static_cast<std::uint32_t>(formula_->pool().size() - start));
  }

  // number = digits [ "." digits ] [ exponent ] | "." digits [ exponent ]
  bool NumberLiteral() {
    const std::size_t start = pos_;
    SkipDigits();
    if (Next() == '.' && IsDigit(After())) {
      ++pos_;
      SkipDigits();
    }
    SkipExponent();
    const std::optional<double> value =
        ParseNumber(text_.substr(start, pos_ - start));
    if (!value.has_value()) {
      // The syntax is right, so the value is past a double: R6's `#VALUE!`.
      return EmitError(ErrorCode::kValue);
    }
    return Emit(Op::kNumber, 0, 1, 0, 0, *value);
  }
  void SkipDigits() {
    while (IsDigit(Next())) {
      ++pos_;
    }
  }
  // An exponent is taken only when digits follow, else its letter is left for
  // the grammar to refuse.
  void SkipExponent() {
    if (Next() != 'e' && Next() != 'E') {
      return;
    }
    const std::size_t save = pos_;
    ++pos_;
    if (Next() == '+' || Next() == '-') {
      ++pos_;
    }
    if (!IsDigit(Next())) {
      pos_ = save;
      return;
    }
    SkipDigits();
  }

  // letters, then a `(` (a call), digits (a reference or a range) or neither
  // (a name no one defined).
  bool Name() {
    const std::size_t start = pos_;
    while (IsLetter(Next())) {
      ++pos_;
    }
    const std::string_view letters = text_.substr(start, pos_ - start);
    if (Next() == '(' || (Next() == ' ' && NextNonSpaceIsBracket())) {
      return Call(letters);
    }
    if (!IsDigit(Next())) {
      return EmitError(ErrorCode::kName);
    }
    return ReferenceOrRange(start);
  }

  [[nodiscard]] bool NextNonSpaceIsBracket() const {
    std::size_t at = pos_;
    while (at < text_.size() && text_[at] == ' ') {
      ++at;
    }
    return at < text_.size() && text_[at] == '(';
  }

  // The reference whose letters start at `start` and whose digits follow,
  // from `pos_`; leaves `pos_` after it.
  Reference ReferenceFrom(std::size_t start) {
    const std::size_t digits = pos_;
    while (IsDigit(Next())) {
      ++pos_;
    }
    const std::string_view letters = text_.substr(start, digits - start);
    if (letters.size() != 1) {
      return {};
    }
    return {ParseAddress(text_.substr(start, pos_ - start))};
  }

  bool ReferenceOrRange(std::size_t start) {
    const Reference first = ReferenceFrom(start);
    if (!Accept(':')) {
      return EmitReference(first);
    }
    SkipSpaces();
    const std::size_t second_start = pos_;
    while (IsLetter(Next())) {
      ++pos_;
    }
    if (pos_ == second_start || !IsDigit(Next())) {
      return false;
    }
    const Reference second = ReferenceFrom(second_start);
    return EmitRange(first, second);
  }

  bool EmitReference(const Reference &reference) {
    if (!reference.cell.has_value()) {
      return EmitError(ErrorCode::kRef);
    }
    const Address cell = *reference.cell;
    return Read({.row_first = cell.row,
                 .row_last = cell.row,
                 .column_first = cell.column,
                 .column_last = cell.column,
                 .range = false}) &&
           Emit(Op::kRef, 0, 1, static_cast<std::uint32_t>(cell.Index()));
  }

  bool EmitRange(const Reference &one, const Reference &other) {
    if (!one.cell.has_value() || !other.cell.has_value()) {
      return EmitError(ErrorCode::kRef);
    }
    const CellBox box{
        .row_first = std::min(one.cell->row, other.cell->row),
        .row_last = std::max(one.cell->row, other.cell->row),
        .column_first = std::min(one.cell->column, other.cell->column),
        .column_last = std::max(one.cell->column, other.cell->column),
        .range = true};
    return Read(box) &&
           Emit(Op::kRange, 0, 1,
                static_cast<std::uint32_t>(
                    Address{.row = box.row_first, .column = box.column_first}
                        .Index()),
                static_cast<std::uint32_t>(
                    Address{.row = box.row_last, .column = box.column_last}
                        .Index()));
  }

  // name "(" [ argument { "," argument } ] ")" for any name; an unknown one
  // is `#NAME?` after its arguments parse, with none of them read.
  bool Call(std::string_view name) {
    if (!Nest()) {
      return false;
    }
    SkipSpaces();
    ++pos_;  // the `(`
    const std::size_t nodes_before = formula_->nodes().size();
    const std::size_t reads_before = formula_->reads().size();
    const int depth_before = depth_;
    const bool is_if = NameIs(name, "IF");
    const std::optional<Function> aggregate = AggregateNamed(name);
    const std::optional<int> count = Arguments(is_if, aggregate.has_value());
    if (!count.has_value()) {
      return false;
    }
    --nesting_;
    if (is_if) {
      return FinishIf(*count, depth_before);
    }
    if (!aggregate.has_value()) {
      formula_->mutable_nodes().Truncate(nodes_before);
      formula_->mutable_reads().Truncate(reads_before);
      depth_ = depth_before;
      return EmitError(ErrorCode::kName);
    }
    if (*count < 1 || *count > kMaxArguments) {
      return Fail(ParseFailure::kSyntax);
    }
    depth_ = depth_before;
    return Emit(Op::kCall, 0, 1, static_cast<std::uint32_t>(*aggregate),
                static_cast<std::uint32_t>(*count));
  }

  // The arguments up to and including the `)`: how many there were. `IF`'s
  // first is followed by its jump and its second by the jump to the end.
  std::optional<int> Arguments(bool is_if, bool is_aggregate) {
    int count = 0;
    if (Accept(')')) {
      return count;
    }
    for (bool more = true; more; more = Accept(',')) {
      SkipSpaces();
      const Argument argument = {.first_node = formula_->nodes().size(),
                                 .starts_with_letter = IsLetter(Next())};
      if (!Compare()) {
        return std::nullopt;
      }
      ++count;
      if (is_aggregate) {
        MarkWholeArgument(argument);
      }
      if (is_if && !AfterIfArgument(count)) {
        return std::nullopt;
      }
    }
    if (!Accept(')')) {
      return std::nullopt;
    }
    return count;
  }

  // An aggregate reads a reference or range that is a whole argument by its
  // cells; one in brackets, or an operand, by its value (Value rules).
  void MarkWholeArgument(const Argument &argument) {
    memory::FallibleVector<Node> &nodes = formula_->mutable_nodes();
    if (!argument.starts_with_letter ||
        nodes.size() != argument.first_node + 1) {
      return;
    }
    Node &node = nodes[argument.first_node];
    if (node.op == Op::kRef) {
      node.op = Op::kRefArg;
    } else if (node.op == Op::kRange) {
      node.op = Op::kRangeArg;
    }
  }

  // After `IF`'s first argument, the jump on its condition; after its second,
  // the jump over the else branch, which starts with the stack as it was
  // before the then branch.
  bool AfterIfArgument(int count) {
    if (count == 1) {
      if_jumps_[static_cast<std::size_t>(nesting_)].condition =
          formula_->nodes().size();
      return Emit(Op::kIfJump, 1, 0);
    }
    if (count == 2) {
      IfJumps &jumps = if_jumps_[static_cast<std::size_t>(nesting_)];
      jumps.over_else = formula_->nodes().size();
      if (!Emit(Op::kJump, 0, 0)) {
        return false;
      }
      --depth_;
      formula_->mutable_nodes()[jumps.condition].a =
          static_cast<std::uint32_t>(formula_->nodes().size());
    }
    return true;
  }

  bool FinishIf(int count, int depth_before) {
    if (count != 2 && count != 3) {
      return Fail(ParseFailure::kSyntax);
    }
    if (count == 2 && !Emit(Op::kNumber, 0, 1)) {
      return false;  // with no else branch, the else is 0
    }
    memory::FallibleVector<Node> &nodes = formula_->mutable_nodes();
    const IfJumps &jumps = if_jumps_[static_cast<std::size_t>(nesting_) + 1];
    const auto end = static_cast<std::uint32_t>(nodes.size());
    nodes[jumps.over_else].a = end;
    nodes[jumps.condition].b = end;
    depth_ = depth_before + 1;
    return true;
  }

  // The jumps of the `IF` being parsed at each depth of nesting.
  struct IfJumps {
    std::size_t condition = 0;
    std::size_t over_else = 0;
  };

  std::string_view text_;
  Formula *formula_;
  std::size_t pos_ = 1;  // after the `=`
  int nesting_ = 0;
  int depth_ = 0;
  int greatest_depth_ = 0;
  std::array<IfJumps, kMaxNesting + 2> if_jumps_{};
  std::optional<ParseFailure> failure_;
};

}  // namespace

std::expected<Formula, ParseFailure> ParseFormula(std::string_view input,
                                                  memory::MemoryPort &memory) {
  Formula formula(memory);
  Parser parser(input, formula);
  if (const std::optional<ParseFailure> failure = parser.Run()) {
    return std::unexpected(*failure);
  }
  return formula;
}

}  // namespace solibre::spreadsheet
// NOLINTEND(cppcoreguidelines-pro-bounds-constant-array-index,misc-no-recursion)
