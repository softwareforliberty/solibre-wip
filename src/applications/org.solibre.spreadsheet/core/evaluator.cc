#include "evaluator.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "address.h"
#include "formula.h"
#include "formula_parser.h"
#include "value.h"

namespace solibre::spreadsheet {

namespace {

// What an item on the stack stands for: a plain value; a reference or range
// that was a whole argument of an aggregate, which it reads by cells.
enum class Shape : std::uint8_t { kPlain, kReference, kRange };

struct Item {
  Value value;
  Shape shape = Shape::kPlain;
  int first = 0;
  int last = 0;
};

Item Plain(const Value &value) {
  return {.value = value, .shape = Shape::kPlain, .first = 0, .last = 0};
}

Value Finite(double number) {
  return std::isfinite(number) ? Value::Number(number)
                               : Value::Error(ErrorCode::kValue);
}

// An operand as arithmetic reads it: empty is 0, a text, a range or an error
// is its error.
struct Operand {
  bool ok = true;
  double number = 0;
  Value error;
};

Operand AsNumber(const Item &item) {
  if (item.shape == Shape::kRange) {
    return {.ok = false, .number = 0, .error = Value::Error(ErrorCode::kValue)};
  }
  switch (item.value.kind) {
    case ValueKind::kEmpty:
      return {.ok = true, .number = 0, .error = {}};
    case ValueKind::kNumber:
      return {.ok = true, .number = item.value.number, .error = {}};
    case ValueKind::kText:
      return {
          .ok = false, .number = 0, .error = Value::Error(ErrorCode::kValue)};
    case ValueKind::kError:
      return {.ok = false, .number = 0, .error = item.value};
  }
  return {.ok = false, .number = 0, .error = Value::Error(ErrorCode::kValue)};
}

Value Arithmetic(Op op, const Item &left, const Item &right) {
  const Operand a = AsNumber(left);
  if (!a.ok) {
    return a.error;
  }
  const Operand b = AsNumber(right);
  if (!b.ok) {
    return b.error;
  }
  switch (op) {
    case Op::kAdd:
      return Finite(a.number + b.number);
    case Op::kSub:
      return Finite(a.number - b.number);
    case Op::kMul:
      return Finite(a.number * b.number);
    case Op::kDiv:
      return b.number == 0 ? Value::Error(ErrorCode::kDivZero)
                           : Finite(a.number / b.number);
    default:
      return Finite(std::pow(a.number, b.number));
  }
}

// How two values order, or that they don't: a number and a text are unequal
// and unordered; an empty cell is 0 against a number, "" against a text and
// equal to another empty.
struct Ordering {
  bool ordered = true;
  int sign = 0;
};

template <typename T>
int SignOf(T left, T right) {
  return static_cast<int>(left > right) - static_cast<int>(left < right);
}

double NumberOf(const Value &value) {
  return value.kind == ValueKind::kNumber ? value.number : 0;
}

std::string_view TextOf(const Value &value) {
  return value.kind == ValueKind::kText ? value.text : std::string_view{};
}

bool Mixed(const Value &a, const Value &b) {
  return (a.kind == ValueKind::kText && b.kind == ValueKind::kNumber) ||
         (a.kind == ValueKind::kNumber && b.kind == ValueKind::kText);
}

Ordering Order(const Value &a, const Value &b) {
  if (Mixed(a, b)) {
    return {.ordered = false, .sign = 0};
  }
  if (a.kind == ValueKind::kText || b.kind == ValueKind::kText) {
    return {.ordered = true, .sign = SignOf(TextOf(a).compare(TextOf(b)), 0)};
  }
  return {.ordered = true, .sign = SignOf(NumberOf(a), NumberOf(b))};
}

bool Holds(Op op, int sign) {
  switch (op) {
    case Op::kEq:
      return sign == 0;
    case Op::kNe:
      return sign != 0;
    case Op::kLt:
      return sign < 0;
    case Op::kGt:
      return sign > 0;
    case Op::kLe:
      return sign <= 0;
    default:
      return sign >= 0;
  }
}

Value Comparison(Op op, const Item &left, const Item &right) {
  for (const Item *item : {&left, &right}) {
    if (item->shape == Shape::kRange) {
      return Value::Error(ErrorCode::kValue);
    }
    if (item->value.IsError()) {
      return item->value;
    }
  }
  const Ordering order = Order(left.value, right.value);
  if (!order.ordered) {
    if (op == Op::kEq || op == Op::kNe) {
      return Value::Number(op == Op::kNe ? 1 : 0);
    }
    return Value::Error(ErrorCode::kValue);
  }
  return Value::Number(Holds(op, order.sign) ? 1 : 0);
}

// The running figures of an aggregate.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Tally {
  double sum = 0;
  double least = 0;
  double greatest = 0;
  std::int64_t count = 0;

  void Add(double number) {
    if (count == 0 || number < least) {
      least = number;
    }
    if (count == 0 || number > greatest) {
      greatest = number;
    }
    sum += number;
    ++count;
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

Value Finish(Function function, const Tally &tally) {
  switch (function) {
    case Function::kSum:
      return Finite(tally.sum);
    case Function::kAverage:
      return tally.count == 0
                 ? Value::Error(ErrorCode::kDivZero)
                 : Finite(tally.sum / static_cast<double>(tally.count));
    case Function::kMin:
      return Value::Number(tally.count == 0 ? 0 : tally.least);
    case Function::kMax:
      return Value::Number(tally.count == 0 ? 0 : tally.greatest);
    case Function::kCount:
      return Value::Number(static_cast<double>(tally.count));
  }
  return Value::Number(0);
}

bool IsFunction(std::uint32_t code) {
  return code <= static_cast<std::uint32_t>(Function::kCount);
}

bool IsCell(std::uint32_t index) {
  return index < static_cast<std::uint32_t>(kCells);
}

class Machine {
 public:
  Machine(const Formula &formula, const CellReader &reader)
      : nodes_(formula.nodes()), pool_(formula.pool()), reader_(&reader) {}

  Value Run() {
    std::size_t at = 0;
    while (at < nodes_.size() && !broken_) {
      at = Step(at);
    }
    if (broken_ || top_ != 1 || stack_[0].shape == Shape::kRange) {
      return Value::Error(ErrorCode::kParse);
    }
    const Value result = stack_[0].value;
    return result.kind == ValueKind::kEmpty ? Value::Number(0) : result;
  }

 private:
  void Push(const Item &item) {
    if (top_ >= static_cast<std::size_t>(kMaxStack)) {
      broken_ = true;
      return;
    }
    ::new (&stack_[top_++]) Item(item);
  }
  Item Pop() {
    if (top_ == 0) {
      broken_ = true;
      return {};
    }
    return stack_[--top_];
  }

  // Does the node at `at`; the index of the next one.
  std::size_t Step(std::size_t at) {
    const Node &node = nodes_[at];
    if (node.op == Op::kIfJump) {
      return IfJump(node, at);
    }
    if (node.op == Op::kJump) {
      return Target(node.a, at);
    }
    Apply(node);
    return at + 1;
  }

  // Does a node that goes on to the next.
  void Apply(const Node &node) {
    switch (node.op) {
      case Op::kNumber:
        Push(Plain(Value::Number(node.number)));
        break;
      case Op::kString:
        PushString(node);
        break;
      case Op::kRef:
      case Op::kRefArg:
        PushReference(node);
        break;
      case Op::kRange:
      case Op::kRangeArg:
        PushRange(node);
        break;
      case Op::kError:
        PushError(node);
        break;
      case Op::kNegate:
        Negate();
        break;
      case Op::kCall:
        Call(node);
        break;
      default:
        Binary(node.op);
        break;
    }
  }

  // A jump goes forward and stays within the formula, or the formula is not
  // well formed.
  std::size_t Target(std::uint32_t to, std::size_t from) {
    if (to <= from || to > nodes_.size()) {
      broken_ = true;
      return nodes_.size();
    }
    return to;
  }

  void PushString(const Node &node) {
    if (static_cast<std::size_t>(node.a) + node.b > pool_.size()) {
      broken_ = true;
      return;
    }
    Push(Plain(Value::Text(pool_.substr(node.a, node.b))));
  }

  void PushReference(const Node &node) {
    if (!IsCell(node.a)) {
      broken_ = true;
      return;
    }
    const auto index = static_cast<int>(node.a);
    const Value value = reader_->Read(index);
    if (node.op == Op::kRefArg) {
      Push({.value = value,
            .shape = Shape::kReference,
            .first = index,
            .last = index});
    } else {
      Push(Plain(value));
    }
  }

  // A range that isn't a whole argument of an aggregate is `#VALUE!`, so it
  // reads no cell here.
  void PushRange(const Node &node) {
    const bool valid = IsCell(node.a) && IsCell(node.b) &&
                       AddressOfIndex(static_cast<int>(node.a)).row <=
                           AddressOfIndex(static_cast<int>(node.b)).row &&
                       AddressOfIndex(static_cast<int>(node.a)).column <=
                           AddressOfIndex(static_cast<int>(node.b)).column;
    if (!valid) {
      broken_ = true;
      return;
    }
    if (node.op == Op::kRange) {
      Push(Plain(Value::Error(ErrorCode::kValue)));
      return;
    }
    Push({.value = Value::Empty(),
          .shape = Shape::kRange,
          .first = static_cast<int>(node.a),
          .last = static_cast<int>(node.b)});
  }

  void PushError(const Node &node) {
    if (node.a > static_cast<std::uint32_t>(ErrorCode::kParse)) {
      broken_ = true;
      return;
    }
    Push(Plain(Value::Error(static_cast<ErrorCode>(node.a))));
  }

  void Negate() {
    const Operand operand = AsNumber(Pop());
    Push(Plain(operand.ok ? Value::Number(-operand.number) : operand.error));
  }

  void Binary(Op op) {
    const Item right = Pop();
    const Item left = Pop();
    const bool arithmetic = op == Op::kAdd || op == Op::kSub ||
                            op == Op::kMul || op == Op::kDiv || op == Op::kPow;
    Push(Plain(arithmetic ? Arithmetic(op, left, right)
                          : Comparison(op, left, right)));
  }

  // Pops the condition: true goes on with the then branch; false to the
  // else branch; an error or a text pushes its error and goes to the end.
  std::size_t IfJump(const Node &node, std::size_t at) {
    const Item condition = Pop();
    if (condition.shape == Shape::kRange ||
        condition.value.kind == ValueKind::kText) {
      Push(Plain(Value::Error(ErrorCode::kValue)));
      return Target(node.b, at);
    }
    if (condition.value.IsError()) {
      Push(Plain(condition.value));
      return Target(node.b, at);
    }
    const bool truth = condition.value.kind == ValueKind::kNumber &&
                       condition.value.number != 0;
    return truth ? at + 1 : Target(node.a, at);
  }

  // An aggregate over the top `count` items: the leftmost error ends it.
  void Call(const Node &node) {
    if (!IsFunction(node.a) || node.b > top_) {
      broken_ = true;
      return;
    }
    const auto function = static_cast<Function>(node.a);
    counting_ = function == Function::kCount;
    const std::size_t base = top_ - node.b;
    Tally tally;
    Value error;
    bool failed = false;
    for (std::size_t i = base; i < top_ && !failed; ++i) {
      failed = Fold(stack_[i], tally, error);
    }
    top_ = base;
    Push(Plain(failed ? error : Finish(function, tally)));
  }

  // Whether the item gave an error, which it leaves in `error`.
  bool Fold(const Item &item, Tally &tally, Value &error) const {
    if (item.shape == Shape::kPlain) {
      return FoldValue(item.value, tally, error);
    }
    if (item.shape == Shape::kReference) {
      return FoldCell(item.value, tally, error);
    }
    const Address first = AddressOfIndex(item.first);
    const Address last = AddressOfIndex(item.last);
    for (int row = first.row; row <= last.row; ++row) {
      for (int column = first.column; column <= last.column; ++column) {
        const Value cell =
            reader_->Read(Address{.row = row, .column = column}.Index());
        if (FoldCell(cell, tally, error)) {
          return true;
        }
      }
    }
    return false;
  }

  // A cell read through a reference or a range: text and empty are skipped,
  // and COUNT skips errors too (R7).
  bool FoldCell(const Value &cell, Tally &tally, Value &error) const {
    if (cell.kind == ValueKind::kNumber) {
      tally.Add(cell.number);
    } else if (cell.IsError() && !counting_) {
      error = cell;
      return true;
    }
    return false;
  }

  // Any other argument: its value, a text giving `#VALUE!`, an error itself.
  static bool FoldValue(const Value &value, Tally &tally, Value &error) {
    if (value.kind == ValueKind::kNumber) {
      tally.Add(value.number);
      return false;
    }
    if (value.kind == ValueKind::kText) {
      error = Value::Error(ErrorCode::kValue);
      return true;
    }
    if (value.IsError()) {
      error = value;
      return true;
    }
    return false;
  }

  std::span<const Node> nodes_;
  std::string_view pool_;
  const CellReader *reader_;
  // Left uninitialised, so that evaluating a cell costs no more than the
  // items it uses.
  // NOLINTBEGIN(cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,cppcoreguidelines-special-member-functions,modernize-use-equals-default)
  union Slots {
    Slots() {}
    Slots(const Slots &) = delete;
    Slots &operator=(const Slots &) = delete;
    Slots(Slots &&) = delete;
    Slots &operator=(Slots &&) = delete;
    ~Slots() {}
    Item items[kMaxStack];
    Item &operator[](std::size_t i) { return items[i]; }
  } stack_;
  // NOLINTEND(cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,cppcoreguidelines-special-member-functions,modernize-use-equals-default)
  std::size_t top_ = 0;
  bool counting_ = false;
  bool broken_ = false;
};

}  // namespace

Value Evaluate(const Formula &formula, const CellReader &reader) {
  Machine machine(formula, reader);
  return machine.Run();
}

}  // namespace solibre::spreadsheet
