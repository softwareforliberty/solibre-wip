#include "grid_cells.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string_view>
#include <vector>

#include "protocol/app.h"
#include "scene/grid_geometry.h"
#include "scene/text_rope.h"

// The tables are arrays carved from the rope allocator, indexed from a
// checked count, so pointer arithmetic is what they are made of.
// NOLINTBEGIN(cppcoreguidelines-pro-bounds-pointer-arithmetic)
namespace solibre::display {
namespace {

// A slot's key is the cell's row and column; two values no cell has stand for
// a slot never used and one whose cell was dropped.
constexpr unsigned kRowShift = 32;
constexpr std::uint64_t kUnused = ~std::uint64_t{0};
constexpr std::uint64_t kDropped = kUnused - 1;
constexpr std::size_t kFirstCapacity = 16;
constexpr std::size_t kFirstEntries = 16;
/// A table is at most this many slots to the cells it holds, after growing.
constexpr std::size_t kSlotsPerCell = 4;

std::uint64_t KeyOf(std::uint32_t row, std::uint32_t column) {
  return (std::uint64_t{row} << kRowShift) | std::uint64_t{column};
}

std::uint32_t RowOf(std::uint64_t key) {
  return static_cast<std::uint32_t>(key >> kRowShift);
}

std::uint32_t ColumnOf(std::uint64_t key) {
  return static_cast<std::uint32_t>(key);
}

// A 64-bit mix, so that cells of a row or column don't crowd one run of slots.
std::size_t Hash(std::uint64_t key) {
  constexpr std::uint64_t kMultiplier = 0xff51afd7ed558ccdULL;
  constexpr int kShift = 33;
  key ^= key >> kShift;
  key *= kMultiplier;
  key ^= key >> kShift;
  return static_cast<std::size_t>(key);
}

bool IsCell(std::uint64_t key) { return key < kDropped; }

bool IsDigit(char character) { return character >= '0' && character <= '9'; }

// Skips an optional sign.
void SkipSign(std::string_view text, std::size_t &at) {
  if (at < text.size() && (text[at] == '+' || text[at] == '-')) {
    ++at;
  }
}

// Skips digits, and gives how many.
std::size_t SkipDigits(std::string_view text, std::size_t &at) {
  const std::size_t from = at;
  while (at < text.size() && IsDigit(text[at])) {
    ++at;
  }
  return at - from;
}

}  // namespace

bool IsNumberText(std::string_view text) {
  constexpr std::size_t kMostBytes = 256;
  if (text.size() > kMostBytes) {
    return false;
  }
  std::size_t at = 0;
  SkipSign(text, at);
  std::size_t digits = SkipDigits(text, at);
  if (at < text.size() && text[at] == '.') {
    ++at;
    digits += SkipDigits(text, at);
  }
  if (digits == 0) {
    return false;
  }
  if (at < text.size() && (text[at] == 'e' || text[at] == 'E')) {
    ++at;
    SkipSign(text, at);
    if (SkipDigits(text, at) == 0) {
      return false;
    }
  }
  if (at != text.size()) {
    return false;
  }
  // The text is Number syntax, which `strtod` reads whole, in the `C` locale
  // the program runs in.
  std::array<char, kMostBytes + 1> copy{};
  std::ranges::copy(text, copy.begin());
  return std::isfinite(std::strtod(copy.data(), nullptr));
}

std::vector<scene::CellPos> GridGroup::Cells() const {
  std::vector<scene::CellPos> cells;
  cells.reserve(count_);
  for (std::size_t i = 0; i < count_; ++i) {
    cells.push_back({.row = entries_[i].row, .column = entries_[i].column});
  }
  return cells;
}

bool GridGroup::Reserve() {
  if (count_ < capacity_) {
    return true;
  }
  const std::size_t wanted =
      capacity_ == 0 ? kFirstEntries : capacity_ * 2;  // doubling
  auto *made = static_cast<Entry *>(allocator_->Allocate(
      wanted * sizeof(Entry)));  // NOLINT(bugprone-sizeof-expression)
  if (made == nullptr) {
    return false;
  }
  if (count_ > 0) {
    std::memcpy(static_cast<void *>(made), static_cast<const void *>(entries_),
                count_ * sizeof(Entry));
  }
  if (entries_ != nullptr) {
    allocator_->Deallocate(entries_, capacity_ * sizeof(Entry));
  }
  entries_ = made;
  capacity_ = wanted;
  return true;
}

bool GridGroup::Add(const CellSet &set) {
  if (refused_ || !Reserve()) {
    refused_ = true;
    return false;
  }
  char *text = nullptr;
  if (!set.text.empty()) {
    text = static_cast<char *>(allocator_->Allocate(set.text.size()));
    if (text == nullptr) {
      refused_ = true;
      return false;
    }
    std::memcpy(text, set.text.data(), set.text.size());
  }
  entries_[count_++] = {.row = set.row,
                        .column = set.column,
                        .kind = set.kind,
                        .text = text,
                        .length = static_cast<std::uint32_t>(set.text.size())};
  return true;
}

void GridGroup::DropPast(std::uint32_t rows, std::uint32_t columns) {
  std::size_t kept = 0;
  for (std::size_t i = 0; i < count_; ++i) {
    const Entry &entry = entries_[i];
    if (entry.row >= rows || entry.column >= columns) {
      if (entry.text != nullptr) {
        allocator_->Deallocate(entry.text, entry.length);
      }
      continue;
    }
    entries_[kept++] = entry;
  }
  count_ = kept;
}

void GridGroup::FreeTexts() {
  for (std::size_t i = 0; i < count_; ++i) {
    if (entries_[i].text != nullptr) {
      allocator_->Deallocate(entries_[i].text, entries_[i].length);
    }
  }
  count_ = 0;
}

void GridGroup::Clear() {
  FreeTexts();
  if (entries_ != nullptr) {
    allocator_->Deallocate(entries_, capacity_ * sizeof(Entry));
  }
  entries_ = nullptr;
  capacity_ = 0;
  refused_ = false;
}

GridCells::~GridCells() {
  for (std::size_t i = 0; i < capacity_; ++i) {
    if (IsCell(slots_[i].key) && slots_[i].text != nullptr) {
      allocator_->Deallocate(slots_[i].text, slots_[i].length);
    }
  }
  if (slots_ != nullptr) {
    allocator_->Deallocate(slots_, capacity_ * sizeof(Slot));
  }
}

std::size_t GridCells::Find(std::uint64_t key) const {
  if (capacity_ == 0) {
    return capacity_;
  }
  const std::size_t mask = capacity_ - 1;
  for (std::size_t at = Hash(key) & mask;; at = (at + 1) & mask) {
    if (slots_[at].key == key) {
      return at;
    }
    if (slots_[at].key == kUnused) {
      return capacity_;
    }
  }
}

std::optional<GridCells::Held> GridCells::At(scene::CellPos cell) const {
  const std::size_t at = Find(KeyOf(cell.row, cell.column));
  if (at == capacity_) {
    return std::nullopt;
  }
  return Held{.kind = slots_[at].kind,
              .text = {slots_[at].text, slots_[at].length}};
}

bool GridCells::Grow(std::size_t inserts) {
  if (2 * (used_ + inserts) <= capacity_) {
    return true;
  }
  std::size_t wanted = std::max(capacity_, kFirstCapacity);
  while (wanted < kSlotsPerCell * (live_ + inserts)) {
    wanted *= 2;
  }
  auto *table =
      static_cast<Slot *>(allocator_->Allocate(wanted * sizeof(Slot)));
  if (table == nullptr) {
    return false;
  }
  for (std::size_t i = 0; i < wanted; ++i) {
    new (&table[i]) Slot{.key = kUnused,
                         .text = nullptr,
                         .length = 0,
                         .kind = protocol::app::CellKind::kStart};
  }
  Slot *const old = slots_;
  const std::size_t old_capacity = capacity_;
  slots_ = table;
  capacity_ = wanted;
  used_ = 0;
  for (std::size_t i = 0; i < old_capacity; ++i) {
    if (!IsCell(old[i].key)) {
      continue;
    }
    std::size_t at = Hash(old[i].key) & (capacity_ - 1);
    while (slots_[at].key != kUnused) {
      at = (at + 1) & (capacity_ - 1);
    }
    slots_[at] = old[i];
    ++used_;
  }
  if (old != nullptr) {
    allocator_->Deallocate(old, old_capacity * sizeof(Slot));
  }
  return true;
}

void GridCells::Erase(std::size_t at) {
  bytes_ -= slots_[at].length;
  if (slots_[at].text != nullptr) {
    allocator_->Deallocate(slots_[at].text, slots_[at].length);
  }
  slots_[at] = {.key = kDropped,
                .text = nullptr,
                .length = 0,
                .kind = protocol::app::CellKind::kStart};
  --live_;
}

void GridCells::Clear(std::uint64_t key) {
  if (const std::size_t at = Find(key); at != capacity_) {
    Erase(at);
  }
}

void GridCells::Put(std::uint64_t key, char *text, std::uint32_t length,
                    protocol::app::CellKind kind) {
  const std::size_t mask = capacity_ - 1;
  std::size_t free = capacity_;
  std::size_t at = Hash(key) & mask;
  for (; slots_[at].key != kUnused; at = (at + 1) & mask) {
    if (slots_[at].key == key) {
      Erase(at);
      free = at;
      break;
    }
    if (slots_[at].key == kDropped && free == capacity_) {
      free = at;
    }
  }
  if (free == capacity_) {
    free = at;
    ++used_;
  }
  slots_[free] = {.key = key, .text = text, .length = length, .kind = kind};
  ++live_;
  bytes_ += length;
}

bool GridCells::Apply(GridGroup &group) {
  if (group.refused_ || group.allocator_ != allocator_) {
    return false;
  }
  std::size_t inserts = 0;
  for (std::size_t i = 0; i < group.count_; ++i) {
    inserts += group.entries_[i].text != nullptr ? 1 : 0;
  }
  if (!Grow(inserts)) {
    return false;
  }
  // From here nothing can fail: each text moves into the table or frees a
  // cell.
  for (std::size_t i = 0; i < group.count_; ++i) {
    const GridGroup::Entry &entry = group.entries_[i];
    const std::uint64_t key = KeyOf(entry.row, entry.column);
    if (entry.text == nullptr) {
      Clear(key);
    } else {
      Put(key, entry.text, entry.length, entry.kind);
    }
  }
  group.count_ = 0;
  return true;
}

void GridCells::Resize(std::uint32_t rows, std::uint32_t columns) {
  for (std::size_t i = 0; i < capacity_; ++i) {
    if (IsCell(slots_[i].key) &&
        (RowOf(slots_[i].key) >= rows || ColumnOf(slots_[i].key) >= columns)) {
      Erase(i);
    }
  }
}

}  // namespace solibre::display
// NOLINTEND(cppcoreguidelines-pro-bounds-pointer-arithmetic)
