#include "grid_copy.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/memory/memory.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>

#include "scene/limits.h"
#include "scene/text_check.h"
#include "scene/text_rope.h"

namespace solibre::toolkit::detail {
namespace {

namespace scene = display::scene;

constexpr std::size_t kCellsPerSet = scene::kMaxCellsPerSet;
constexpr std::size_t kBytesPerSet = scene::kMaxCellSetTextBytes;
// An exponent past this is the same as this, for a double.
constexpr std::int64_t kExponentCap = 100000;
constexpr std::int64_t kDecimal = 10;
// The decimal exponent of the largest double's first digit, plus one.
constexpr std::int64_t kDoubleDigits = 309;
constexpr std::size_t kSignificant = 20;
// The least 20 digits that round to infinity: 1.7976931348623158079e308.
constexpr std::string_view kInfinityFrom = "17976931348623158079";

bool IsDigit(char byte) { return byte >= '0' && byte <= '9'; }

// What the digits of a number's mantissa say of its size.
struct Mantissa {
  std::size_t digits = 0;
  // The digits from the first non-zero one, to `kSignificant`, padded with
  // zeros; empty for a number of no non-zero digit.
  std::string significant;
  // The digits before the point from the first non-zero one.
  std::int64_t integer_digits = 0;
  // The zeros after the point before the first non-zero digit.
  std::int64_t fraction_zeros = 0;
  // How many of the significant digits are taken.
  std::size_t taken = 0;
};

// Counts one more digit, before or after the point.
void AddDigit(Mantissa &mantissa, char digit, bool after_point) {
  ++mantissa.digits;
  if (digit == '0' && mantissa.taken == 0) {
    mantissa.fraction_zeros += after_point ? 1 : 0;
    return;
  }
  mantissa.integer_digits += after_point ? 0 : 1;
  if (mantissa.taken < kSignificant) {
    mantissa.significant[mantissa.taken++] = digit;
  }
}

// Reads the mantissa at `at`, which it leaves after it, or none when it has a
// second point.
std::optional<Mantissa> ReadMantissa(std::string_view text, std::size_t &at) {
  Mantissa mantissa;
  mantissa.significant.assign(kSignificant, '0');
  bool seen_point = false;
  for (; at < text.size() && (IsDigit(text[at]) || text[at] == '.'); ++at) {
    if (text[at] != '.') {
      AddDigit(mantissa, text[at], seen_point);
    } else if (seen_point) {
      return std::nullopt;
    } else {
      seen_point = true;
    }
  }
  if (mantissa.taken == 0) {
    mantissa.significant.clear();
  }
  return mantissa;
}

// Steps over a sign at `at`, and says whether it was a minus.
bool SkipSign(std::string_view text, std::size_t &at) {
  const bool has_sign =
      at < text.size() && (text[at] == '-' || text[at] == '+');
  const bool negative = has_sign && text[at] == '-';
  at += has_sign ? 1 : 0;
  return negative;
}

// Reads an exponent's sign and digits at `at`, which it leaves after them,
// or none when it has no digit.
std::optional<std::int64_t> ReadExponent(std::string_view text,
                                         std::size_t &at) {
  const bool negative = SkipSign(text, at);
  const std::size_t from = at;
  std::int64_t value = 0;
  for (; at < text.size() && IsDigit(text[at]); ++at) {
    value = std::min(kExponentCap, value * kDecimal + (text[at] - '0'));
  }
  if (at == from) {
    return std::nullopt;
  }
  return negative ? -value : value;
}

// Whether a mantissa of `exponent` is below infinity.
bool IsBelowInfinity(const Mantissa &mantissa, std::int64_t exponent) {
  // The decimal exponent of the first digit, plus one.
  const std::int64_t magnitude =
      (mantissa.integer_digits > 0 ? mantissa.integer_digits
                                   : -mantissa.fraction_zeros) +
      exponent;
  if (magnitude != kDoubleDigits) {
    return magnitude < kDoubleDigits;
  }
  // In [1e308, 1e309): finite below the largest double and the half of its
  // last step above it, which is where the nearest double is infinity.
  return std::string_view(mantissa.significant) < kInfinityFrom;
}

// Whether `text` is a finite number in Number syntax (spreadsheet R2): an
// optional sign, digits with at most one `.` among or before them and at
// least one digit, then optionally `e` or `E`, an optional sign and digits.
bool IsFiniteNumber(std::string_view text) {
  std::size_t at = 0;
  SkipSign(text, at);
  const auto mantissa = ReadMantissa(text, at);
  if (!mantissa || mantissa->digits == 0) {
    return false;
  }
  std::int64_t exponent = 0;
  if (at < text.size() && (text[at] == 'e' || text[at] == 'E')) {
    ++at;
    const auto read = ReadExponent(text, at);
    exponent = read.value_or(0);
    if (!read) {
      return false;
    }
  }
  return at == text.size() && (mantissa->significant.empty() ||
                               IsBelowInfinity(*mantissa, exponent));
}

// Whether `text` can be the shown text of a cell of `kind`: UTF-8 text, and a
// finite number for a number.
bool IsShownText(std::string_view text, CellKind kind) {
  return scene::IsText(text) &&
         (kind != CellKind::kNumber || IsFiniteNumber(text));
}

// Calls `on_end(index)` with the index past the last cell of each set the
// cells make: a set ends at 256 cells or 8,192 bytes of text.
template <typename OnEnd>
void ForEachSetEnd(std::span<const GroupCell> cells, OnEnd on_end) {
  std::size_t in_set = 0;
  std::size_t bytes = 0;
  for (std::size_t at = 0; at < cells.size(); ++at) {
    const std::size_t size = cells[at].text.Size();
    if (in_set > 0 && (in_set == kCellsPerSet || bytes + size > kBytesPerSet)) {
      on_end(at);
      in_set = 0;
      bytes = 0;
    }
    ++in_set;
    bytes += size;
  }
  if (in_set > 0) {
    on_end(cells.size());
  }
}

}  // namespace

GridCopy::GridCopy(memory::MemoryPort &memory)
    : memory_(&memory),
      rope_memory_(memory),
      cells_(memory),
      changed_(memory),
      sent_(memory) {}

std::size_t GridCopy::Find(Cell cell) const {
  const auto items = cells_.view();
  const auto found =
      std::ranges::lower_bound(items, cell, {}, &CopiedCell::cell);
  return static_cast<std::size_t>(found - items.begin());
}

bool GridCopy::MakeRoom(bool exists, bool flagged) {
  const bool cell_room = exists || cells_.Reserve(cells_.size() + 1);
  return cell_room && (flagged || changed_.Reserve(changed_.size() + 1));
}

std::expected<void, Error> GridCopy::Set(Cell cell, std::string_view text,
                                         CellKind kind) {
  if (!IsShownText(text, kind)) {
    return std::unexpected(Error::kTextInvalid);
  }
  const std::size_t index = Find(cell);
  const bool exists = index < cells_.size() && cells_[index].cell == cell;
  const bool flagged = exists && cells_[index].changed;
  // Everything that can fail is done before anything changes.
  if (!MakeRoom(exists, flagged)) {
    return std::unexpected(Error::kNoMemory);
  }
  auto rope = text.empty() ? scene::TextRope::Result(scene::TextRope())
                           : scene::TextRope::FromBytes(text, rope_memory_);
  if (!rope) {
    return std::unexpected(Error::kNoMemory);
  }
  if (exists) {
    cells_[index] = CopiedCell{
        .cell = cell, .kind = kind, .text = std::move(*rope), .changed = true};
  } else {
    cells_.InsertReserved(index, CopiedCell{.cell = cell,
                                            .kind = kind,
                                            .text = std::move(*rope),
                                            .changed = true});
  }
  if (!flagged) {
    changed_.PushReserved(cell);
  }
  return {};
}

void GridCopy::Resize(std::uint32_t rows, std::uint32_t columns) {
  const auto outside = [rows, columns](Cell cell) {
    return cell.row >= rows || cell.column >= columns;
  };
  cells_.EraseIf([&](const CopiedCell &held) { return outside(held.cell); });
  changed_.EraseIf(outside);
  sent_.EraseIf(outside);
}

const CopiedCell *GridCopy::At(Cell cell) const {
  const std::size_t index = Find(cell);
  if (index >= cells_.size() || cells_[index].cell != cell ||
      cells_[index].text.Size() == 0) {
    return nullptr;
  }
  return &cells_[index];
}

bool GridCopy::Collect(memory::FallibleVector<GroupCell> &cells) {
  const auto add = [&cells](const CopiedCell &held) {
    cells.PushReserved(
        GroupCell{.cell = held.cell, .kind = held.kind, .text = held.text});
  };
  if (all_changed_) {
    // Every cell with a text, and each clear that is still to be sent.
    const auto sent = [](const CopiedCell &held) {
      return held.text.Size() > 0 || held.changed;
    };
    if (!cells.Reserve(static_cast<std::size_t>(
            std::ranges::count_if(cells_.view(), sent)))) {
      return false;
    }
    for (const CopiedCell &held : cells_.view()) {
      if (sent(held)) {
        add(held);
      }
    }
    return true;
  }
  std::ranges::sort(changed_.items());
  if (!cells.Reserve(changed_.size())) {
    return false;
  }
  for (const Cell cell : changed_.view()) {
    add(cells_[Find(cell)]);
  }
  return true;
}

std::expected<std::optional<CellGroup>, Error> GridCopy::TakeGroup() {
  if (!HasUnsent()) {
    return std::optional<CellGroup>();
  }
  memory::FallibleVector<GroupCell> cells(*memory_);
  memory::FallibleVector<std::size_t> ends(*memory_);
  if (!Collect(cells)) {
    return std::unexpected(Error::kNoMemory);
  }
  if (cells.empty()) {
    // A new session of a copy with nothing in it has nothing to send.
    all_changed_ = false;
    return std::optional<CellGroup>();
  }
  std::size_t sets = 0;
  ForEachSetEnd(cells.view(), [&sets](std::size_t) { ++sets; });
  if (!ends.Reserve(sets) || !sent_.Reserve(cells.size())) {
    return std::unexpected(Error::kNoMemory);
  }
  // Nothing fails from here.
  ForEachSetEnd(cells.view(),
                [&ends](std::size_t end) { ends.PushReserved(end); });
  sent_.Clear();
  for (const GroupCell &cell : cells.view()) {
    sent_.PushReserved(cell.cell);
  }
  for (CopiedCell &held : cells_.items()) {
    held.changed = false;
  }
  changed_.Clear();
  all_changed_ = false;
  outstanding_ = true;
  return std::optional<CellGroup>(CellGroup(std::move(cells), std::move(ends)));
}

bool GridCopy::Answered(bool refused) {
  if (!outstanding_) {
    return false;
  }
  outstanding_ = false;
  if (refused && !all_changed_) {
    // The cells go again as the app last set them. Room for them is looked
    // for first; without it every cell is changed, which carries them too.
    if (!changed_.Reserve(changed_.size() + sent_.size())) {
      all_changed_ = true;
    } else {
      for (const Cell cell : sent_.view()) {
        const std::size_t index = Find(cell);
        if (index < cells_.size() && cells_[index].cell == cell &&
            !cells_[index].changed) {
          cells_[index].changed = true;
          changed_.PushReserved(cell);
        }
      }
    }
  }
  sent_.Clear();
  return true;
}

void GridCopy::Replay() {
  outstanding_ = false;
  sent_.Clear();
  all_changed_ = true;
}

}  // namespace solibre::toolkit::detail
