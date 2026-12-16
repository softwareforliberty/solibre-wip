// A parsed formula (spreadsheet R3, design Approach): postfix nodes in a flat
// array, the literal strings, and the references and ranges as written, which
// the dependency index and the evaluator read. Pure.
#ifndef SOLIBRE_SPREADSHEET_CORE_FORMULA_H_
#define SOLIBRE_SPREADSHEET_CORE_FORMULA_H_

#include <cstdint>
#include <span>
#include <string_view>

#include <solibre/toolkit/memory.h>

// Plain data: its members are its interface. Accessors are named as a plain
// container's.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,readability-identifier-naming)
namespace solibre::spreadsheet {

/// What a node does to the evaluation stack.
enum class Op : std::uint8_t {
  kNumber,    // pushes `number`
  kString,    // pushes the text at offset `a`, length `b`, of the pool
  kRef,       // pushes the value of the cell with index `a`
  kRefArg,    // as kRef, for a reference that is a whole aggregate argument
  kRange,     // a range not a whole aggregate argument: pushes `#VALUE!`
  kRangeArg,  // a range that is a whole aggregate argument: cells `a` to `b`
  kError,     // pushes the error `a` (an ErrorCode)
  kNegate,
  kAdd,
  kSub,
  kMul,
  kDiv,
  kPow,
  kEq,
  kNe,
  kLt,
  kGt,
  kLe,
  kGe,
  kCall,    // an aggregate (`a`, a Function) over `b` arguments
  kIfJump,  // pops the condition: false goes to `a`, an error or a text, whose
            // error it pushes, to `b`
  kJump,    // to `a`
};

enum class Function : std::uint8_t { kSum, kAverage, kMin, kMax, kCount };

struct Node {
  Op op = Op::kNumber;
  std::uint32_t a = 0;
  std::uint32_t b = 0;
  double number = 0;
};

/// A box of cells a formula reads, corners inclusive, the first corner the
/// upper left: a reference is a box of one cell, with `range` false.
struct CellBox {
  int row_first = 0;
  int row_last = 0;
  int column_first = 0;
  int column_last = 0;
  bool range = false;
  friend bool operator==(const CellBox &, const CellBox &) = default;

  /// How many cells the box holds.
  [[nodiscard]] constexpr std::int64_t Cells() const {
    return static_cast<std::int64_t>(row_last - row_first + 1) *
           (column_last - column_first + 1);
  }
};

/// A formula as the parser gives it. It owns its memory through the port.
class Formula {
 public:
  explicit Formula(toolkit::MemoryPort &memory)
      : nodes_(memory), pool_(memory), reads_(memory) {}

  [[nodiscard]] std::span<const Node> nodes() const { return nodes_.view(); }
  [[nodiscard]] std::string_view pool() const { return pool_.view(); }
  /// What the formula reads, as written: each reference and range once per
  /// appearance.
  [[nodiscard]] std::span<const CellBox> reads() const { return reads_.view(); }
  /// The range cells of the formula: the cells of every range, a range
  /// written twice counted twice, a reference none (R3).
  [[nodiscard]] std::int64_t RangeCells() const {
    std::int64_t cells = 0;
    for (const CellBox &box : reads_.view()) {
      cells += box.range ? box.Cells() : 0;
    }
    return cells;
  }

  // For the parser, which builds it.
  toolkit::FallibleVector<Node> &mutable_nodes() { return nodes_; }
  toolkit::FallibleText &mutable_pool() { return pool_; }
  toolkit::FallibleVector<CellBox> &mutable_reads() { return reads_; }

 private:
  toolkit::FallibleVector<Node> nodes_;
  toolkit::FallibleText pool_;
  toolkit::FallibleVector<CellBox> reads_;
};

}  // namespace solibre::spreadsheet
// NOLINTEND(misc-non-private-member-variables-in-classes,readability-identifier-naming)

#endif  // SOLIBRE_SPREADSHEET_CORE_FORMULA_H_
