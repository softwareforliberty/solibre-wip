// Where an app's data gets its memory (app-framework R31, toolkit-parts R58,
// ADR 0026, spreadsheet R49): a port that says when it can't, and the small
// containers over it that report the same. No `std::` container holds such
// data, as one that can't allocate aborts under `-fno-exceptions`.
// Header-only, naming the standard library alone.
#ifndef SOLIBRE_MEMORY_MEMORY_H_
#define SOLIBRE_MEMORY_MEMORY_H_

#include <algorithm>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>

// The containers take the standard containers' lower-case accessors, which
// range-for and the standard algorithms look for, and index memory they
// allocated themselves: the pointer arithmetic is the point of them.
// NOLINTBEGIN(readability-identifier-naming,cppcoreguidelines-pro-bounds-pointer-arithmetic)
namespace solibre::memory {

/// A source of memory.
class MemoryPort {
 public:
  MemoryPort() = default;
  MemoryPort(const MemoryPort &) = delete;
  MemoryPort &operator=(const MemoryPort &) = delete;
  MemoryPort(MemoryPort &&) = delete;
  MemoryPort &operator=(MemoryPort &&) = delete;
  virtual ~MemoryPort() = default;

  /// A block of `bytes`, aligned for any standard type, or nothing when it
  /// can't give one, as for no bytes. Never a null pointer.
  [[nodiscard]] virtual std::optional<void *> Allocate(std::size_t bytes) = 0;
  /// Gives back a block `Allocate` gave for `bytes`, and only such a block.
  virtual void Free(void *memory, std::size_t bytes) = 0;
};

/// The process's heap.
inline MemoryPort &HeapMemory() {
  class Heap final : public MemoryPort {
   public:
    std::optional<void *> Allocate(std::size_t bytes) override {
      // The heap is this port's one allocator.
      // NOLINTNEXTLINE(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
      void *memory = bytes == 0 ? nullptr : std::malloc(bytes);
      return memory == nullptr ? std::nullopt : std::optional<void *>(memory);
    }
    void Free(void *memory, std::size_t /*bytes*/) override {
      // NOLINTNEXTLINE(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
      std::free(memory);
    }
  };
  static Heap heap;
  return heap;
}

/// A growable array whose growth can fail. Its values are moved, which can't
/// fail, when it grows.
template <typename T>
class FallibleVector {
  static_assert(std::is_nothrow_move_constructible_v<T>);
  static_assert(alignof(T) <= alignof(std::max_align_t));

 public:
  /// The room the first `PushBack` makes: a few values, so that a vector of
  /// a handful never grows twice.
  static constexpr std::size_t kFirstRoom = 4;

  /// An empty vector that takes its memory from `memory`, which outlives it.
  explicit FallibleVector(MemoryPort &memory) : memory_(&memory) {}
  FallibleVector(const FallibleVector &) = delete;
  FallibleVector &operator=(const FallibleVector &) = delete;
  /// Takes `other`'s values and room, leaving it empty.
  FallibleVector(FallibleVector &&other) noexcept
      : memory_(other.memory_),
        data_(std::exchange(other.data_, nullptr)),
        size_(std::exchange(other.size_, 0)),
        capacity_(std::exchange(other.capacity_, 0)) {}
  /// Frees its own values, then takes `other`'s, leaving it empty.
  FallibleVector &operator=(FallibleVector &&other) noexcept {
    if (this != &other) {
      Release();
      memory_ = other.memory_;
      data_ = std::exchange(other.data_, nullptr);
      size_ = std::exchange(other.size_, 0);
      capacity_ = std::exchange(other.capacity_, 0);
    }
    return *this;
  }
  ~FallibleVector() { Release(); }

  /// Makes room for `count` values in all, growing to twice the room it has
  /// when that is more, so that a caller reserving one more each time costs
  /// the allocations of a doubling, and to `count` alone when the doubling is
  /// more than there is; false, changing nothing, when there is none.
  [[nodiscard]] bool Reserve(std::size_t count) {
    if (count <= capacity_) {
      return true;
    }
    if (count > MostValues()) {
      return false;
    }
    std::size_t room = RoomFor(count);
    std::optional<void *> block = memory_->Allocate(room * sizeof(T));
    if (!block.has_value() && room > count) {
      // Only the doubling was too much: what was asked for may still be there.
      room = count;
      block = memory_->Allocate(room * sizeof(T));
    }
    if (!block.has_value()) {
      return false;
    }
    T *grown = static_cast<T *>(*block);
    for (std::size_t i = 0; i < size_; ++i) {
      std::construct_at(grown + i, std::move(data_[i]));
      std::destroy_at(data_ + i);
    }
    FreeBlock();
    data_ = grown;
    capacity_ = room;
    return true;
  }
  /// The bytes more that `Reserve(count)` would take from the port in all:
  /// none when there is room already, and the most a size_t holds when no
  /// room that large can be.
  [[nodiscard]] std::size_t GrowthBytes(std::size_t count) const {
    if (count <= capacity_) {
      return 0;
    }
    if (count > MostValues()) {
      return std::numeric_limits<std::size_t>::max();
    }
    return (RoomFor(count) - capacity_) * sizeof(T);
  }
  /// Adds `value` at the end; false, changing nothing, when there is no room
  /// for it.
  [[nodiscard]] bool PushBack(T value) {
    if (size_ == capacity_ && !Reserve(std::max(kFirstRoom, size_ + 1))) {
      return false;
    }
    std::construct_at(data_ + size_, std::move(value));
    ++size_;
    return true;
  }
  /// Adds `values` at the end; false, changing nothing, when there is no room
  /// for them.
  [[nodiscard]] bool Append(std::span<const T> values)
    requires std::is_trivially_copyable_v<T>
  {
    if (!Reserve(size_ + values.size())) {
      return false;
    }
    if (!values.empty()) {
      assert(data_ != nullptr);  // Reserve gave room for the values.
      std::memcpy(data_ + size_, values.data(), values.size() * sizeof(T));
    }
    size_ += values.size();
    return true;
  }
  /// Puts `value` at `index`, at most the size, the later ones shifting up,
  /// in room that `Reserve` made: never fails.
  void InsertReserved(std::size_t index, T value) {
    assert(index <= size_ && size_ < capacity_);
    for (std::size_t at = size_; at > index; --at) {
      std::construct_at(data_ + at, std::move(data_[at - 1]));
      std::destroy_at(data_ + at - 1);
    }
    std::construct_at(data_ + index, std::move(value));
    ++size_;
  }
  /// Adds `value` at the end, in room that `Reserve` made: never fails.
  void PushReserved(T value) { InsertReserved(size_, std::move(value)); }
  /// Removes the first value equal to `value`, the last taking its place.
  /// Never allocates.
  bool EraseOne(const T &value)
    requires std::equality_comparable<T>
  {
    for (std::size_t i = 0; i < size_; ++i) {
      if (data_[i] == value) {
        std::destroy_at(data_ + i);
        if (i + 1 != size_) {
          std::construct_at(data_ + i, std::move(data_[size_ - 1]));
          std::destroy_at(data_ + size_ - 1);
        }
        --size_;
        return true;
      }
    }
    return false;
  }
  /// Removes the values for which `drop` says true, keeping the order.
  template <typename Drop>
  void EraseIf(Drop drop) {
    std::size_t kept = 0;
    for (std::size_t i = 0; i < size_; ++i) {
      if (drop(data_[i])) {
        std::destroy_at(data_ + i);
        continue;
      }
      if (kept != i) {
        std::construct_at(data_ + kept, std::move(data_[i]));
        std::destroy_at(data_ + i);
      }
      ++kept;
    }
    size_ = kept;
  }
  /// Removes the last value; nothing when there is none.
  void PopBack() {
    if (size_ != 0) {
      std::destroy_at(data_ + --size_);
    }
  }
  /// Removes the values from `size` on; nothing when it is no less than the
  /// size.
  void Truncate(std::size_t size) {
    while (size_ > size) {
      PopBack();
    }
  }
  /// Removes every value, keeping the room.
  void Clear() { Truncate(0); }
  /// Removes every value and frees the room.
  void Release() {
    Clear();
    FreeBlock();
    data_ = nullptr;
    capacity_ = 0;
  }

  /// The number of values held.
  [[nodiscard]] std::size_t size() const { return size_; }
  /// Whether no value is held.
  [[nodiscard]] bool empty() const { return size_ == 0; }
  /// The values' first place, or null when there is no room.
  [[nodiscard]] T *data() { return data_; }
  /// The values' first place, or null when there is no room.
  [[nodiscard]] const T *data() const { return data_; }
  /// The value at `i`, which is below the size: the debug and sanitizer
  /// builds stop the program on one that isn't.
  template <std::integral I>
  [[nodiscard]] T &operator[](I i) {
    assert(static_cast<std::size_t>(i) < size_);
    return data_[static_cast<std::size_t>(i)];
  }
  /// The value at `i`, which is below the size, as the other does.
  template <std::integral I>
  [[nodiscard]] const T &operator[](I i) const {
    assert(static_cast<std::size_t>(i) < size_);
    return data_[static_cast<std::size_t>(i)];
  }
  /// The values, which stay until the vector changes.
  [[nodiscard]] std::span<const T> view() const { return {data_, size_}; }
  /// The values, to change in place.
  [[nodiscard]] std::span<T> items() { return {data_, size_}; }
  /// The memory it takes room from.
  [[nodiscard]] MemoryPort &memory() const { return *memory_; }

 private:
  // The most values a size_t of bytes holds.
  [[nodiscard]] static constexpr std::size_t MostValues() {
    return std::numeric_limits<std::size_t>::max() / sizeof(T);
  }
  // The room a reserve of `count` (more than there is, and no more than
  // `MostValues`) asks for first: twice the room there is, or `count`.
  [[nodiscard]] std::size_t RoomFor(std::size_t count) const {
    return std::max(count, std::min(capacity_ * 2, MostValues()));
  }
  // Gives the room back; the values are gone already.
  void FreeBlock() {
    if (data_ != nullptr) {
      memory_->Free(data_, capacity_ * sizeof(T));
    }
  }

  MemoryPort *memory_;
  T *data_ = nullptr;
  std::size_t size_ = 0;
  std::size_t capacity_ = 0;
};

/// Bytes of text whose copy can fail.
class FallibleText {
 public:
  /// Empty text that takes its memory from `memory`, which outlives it.
  explicit FallibleText(MemoryPort &memory) : bytes_(memory) {}

  /// Makes the text a copy of `text`; false, keeping the old text, when there
  /// is no memory.
  [[nodiscard]] bool Assign(std::string_view text) {
    if (text.empty()) {
      bytes_.Clear();
      return true;
    }
    FallibleVector<char> copy(bytes_.memory());
    if (!copy.Append({text.data(), text.size()})) {
      return false;
    }
    bytes_ = std::move(copy);
    return true;
  }
  /// Adds `text` at the end; false, changing nothing, when there is no room.
  [[nodiscard]] bool Append(std::string_view text) {
    return bytes_.Append({text.data(), text.size()});
  }
  /// Makes room for `size` bytes in all, so that views stay valid while the
  /// text grows to it.
  [[nodiscard]] bool Reserve(std::size_t size) { return bytes_.Reserve(size); }
  /// The bytes more that `Append` of `added` bytes would take from the port:
  /// none when there is room already.
  [[nodiscard]] std::size_t GrowthBytes(std::size_t added) const {
    return bytes_.GrowthBytes(bytes_.size() + added);
  }
  /// Empties the text, keeping the room.
  void Clear() { bytes_.Clear(); }
  /// Empties the text and frees the room.
  void Release() { bytes_.Release(); }
  /// The text, which stays until the text changes.
  [[nodiscard]] std::string_view view() const {
    return {bytes_.data(), bytes_.size()};
  }
  /// The memory it takes room from.
  [[nodiscard]] MemoryPort &memory() const { return bytes_.memory(); }

 private:
  FallibleVector<char> bytes_;
};

/// A fixed array of `T`, built in one allocation that can fail.
template <typename T>
class FallibleArray {
 public:
  /// An array of no values.
  FallibleArray() = default;
  FallibleArray(const FallibleArray &) = delete;
  FallibleArray &operator=(const FallibleArray &) = delete;
  /// Takes `other`'s values, leaving it empty.
  FallibleArray(FallibleArray &&other) noexcept
      : memory_(other.memory_),
        data_(std::exchange(other.data_, nullptr)),
        size_(std::exchange(other.size_, 0)) {}
  /// Destroys its own values, then takes `other`'s, leaving it empty.
  FallibleArray &operator=(FallibleArray &&other) noexcept {
    if (this != &other) {
      Destroy();
      memory_ = other.memory_;
      data_ = std::exchange(other.data_, nullptr);
      size_ = std::exchange(other.size_, 0);
    }
    return *this;
  }
  ~FallibleArray() { Destroy(); }

  /// Replaces the array by `size` values, each from `make(index)`; false,
  /// keeping the old array, when there is no memory for it.
  template <typename Make>
  [[nodiscard]] bool Build(MemoryPort &memory, std::size_t size, Make make) {
    std::optional<void *> block;
    if (size != 0) {
      if (size > std::numeric_limits<std::size_t>::max() / sizeof(T)) {
        return false;
      }
      block = memory.Allocate(size * sizeof(T));
      if (!block.has_value()) {
        return false;
      }
    }
    Destroy();
    memory_ = &memory;
    data_ = block.has_value() ? static_cast<T *>(*block) : nullptr;
    size_ = size;
    for (std::size_t i = 0; i < size; ++i) {
      ::new (static_cast<void *>(data_ + i)) T(make(i));
    }
    return true;
  }

  // jscpd:ignore-start (the two containers index their storage alike)
  /// The number of values.
  [[nodiscard]] std::size_t size() const { return size_; }
  /// The values' first place, or null when there are none.
  [[nodiscard]] T *data() { return data_; }
  /// The value at `i`, which is below the size: the debug and sanitizer
  /// builds stop the program on one that isn't.
  template <std::integral I>
  [[nodiscard]] T &operator[](I i) {
    assert(static_cast<std::size_t>(i) < size_);
    // NOLINTNEXTLINE(clang-analyzer-core.uninitialized.UndefReturn)
    return data_[static_cast<std::size_t>(i)];
  }
  /// The value at `i`, which is below the size, as the other does.
  template <std::integral I>
  [[nodiscard]] const T &operator[](I i) const {
    assert(static_cast<std::size_t>(i) < size_);
    return data_[static_cast<std::size_t>(i)];
  }
  // jscpd:ignore-end

 private:
  void Destroy() {
    for (std::size_t i = 0; i < size_; ++i) {
      data_[i].~T();
    }
    if (data_ != nullptr) {
      memory_->Free(data_, size_ * sizeof(T));
    }
    data_ = nullptr;
    size_ = 0;
  }

  MemoryPort *memory_ = nullptr;
  T *data_ = nullptr;
  std::size_t size_ = 0;
};

}  // namespace solibre::memory
// NOLINTEND(readability-identifier-naming,cppcoreguidelines-pro-bounds-pointer-arithmetic)

#endif  // SOLIBRE_MEMORY_MEMORY_H_
