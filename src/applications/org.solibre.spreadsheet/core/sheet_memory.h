// Where a sheet gets its memory (spreadsheet R49, ADR 0020): a port that says
// when it can't, and the small containers over it that report the same. No
// `std::` container holds sheet data, as one that can't allocate aborts under
// `-fno-exceptions`. Pure.
#ifndef SOLIBRE_SPREADSHEET_CORE_SHEET_MEMORY_H_
#define SOLIBRE_SPREADSHEET_CORE_SHEET_MEMORY_H_

#include <concepts>
#include <cstddef>
#include <cstring>
#include <limits>
#include <new>
#include <span>
#include <string_view>
#include <type_traits>
#include <utility>

// The containers take the standard containers' lower-case accessors, which
// range-for and the standard algorithms look for, and index memory they
// allocated themselves: the pointer arithmetic is the point of them.
// NOLINTBEGIN(readability-identifier-naming,cppcoreguidelines-pro-bounds-pointer-arithmetic)
namespace solibre::spreadsheet {

/// The allocator of a sheet. `Allocate` gives null when it can't, and for
/// zero bytes.
class SheetMemory {
 public:
  SheetMemory() = default;
  SheetMemory(const SheetMemory &) = delete;
  SheetMemory &operator=(const SheetMemory &) = delete;
  SheetMemory(SheetMemory &&) = delete;
  SheetMemory &operator=(SheetMemory &&) = delete;
  virtual ~SheetMemory() = default;

  [[nodiscard]] virtual void *Allocate(std::size_t bytes) = 0;
  /// Gives back what `Allocate` gave for `bytes`; null is allowed.
  virtual void Free(void *memory, std::size_t bytes) = 0;
};

/// The process's heap.
SheetMemory &HeapMemory();

/// A growable array of trivially copyable values whose growth can fail.
template <typename T>
class FallibleVector {
  static_assert(std::is_trivially_copyable_v<T>);

 public:
  explicit FallibleVector(SheetMemory &memory) : memory_(&memory) {}
  FallibleVector(const FallibleVector &) = delete;
  FallibleVector &operator=(const FallibleVector &) = delete;
  FallibleVector(FallibleVector &&other) noexcept
      : memory_(other.memory_),
        data_(std::exchange(other.data_, nullptr)),
        size_(std::exchange(other.size_, 0)),
        capacity_(std::exchange(other.capacity_, 0)) {}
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

  /// Makes room for `count` values in all; false, changing nothing, when
  /// there is none.
  [[nodiscard]] bool Reserve(std::size_t count) {
    if (count <= capacity_) {
      return true;
    }
    if (count > std::numeric_limits<std::size_t>::max() / sizeof(T)) {
      return false;
    }
    T *grown = static_cast<T *>(memory_->Allocate(count * sizeof(T)));
    if (grown == nullptr) {
      return false;
    }
    if (size_ != 0 && data_ != nullptr) {
      std::memcpy(grown, data_, size_ * sizeof(T));
    }
    memory_->Free(data_, capacity_ * sizeof(T));
    data_ = grown;
    capacity_ = count;
    return true;
  }
  [[nodiscard]] bool PushBack(const T &value) {
    if (size_ == capacity_ && !Reserve(capacity_ == 0 ? 4 : capacity_ * 2)) {
      return false;
    }
    data_[size_++] = value;
    return true;
  }
  [[nodiscard]] bool Append(std::span<const T> values) {
    if (!Reserve(size_ + values.size())) {
      return false;
    }
    if (!values.empty() && data_ != nullptr) {
      std::memcpy(data_ + size_, values.data(), values.size() * sizeof(T));
    }
    size_ += values.size();
    return true;
  }
  /// Removes the first value equal to `value`, the last taking its place.
  /// Never allocates.
  bool EraseOne(const T &value) {
    for (std::size_t i = 0; i < size_; ++i) {
      if (data_[i] == value) {
        data_[i] = data_[--size_];
        return true;
      }
    }
    return false;
  }
  void PopBack() { --size_; }
  /// Sets the size to at most the capacity.
  void Resize(std::size_t size) { size_ = size < capacity_ ? size : capacity_; }
  void Clear() { size_ = 0; }
  /// Frees everything.
  void Release() {
    memory_->Free(data_, capacity_ * sizeof(T));
    data_ = nullptr;
    size_ = 0;
    capacity_ = 0;
  }

  [[nodiscard]] std::size_t size() const { return size_; }
  [[nodiscard]] bool empty() const { return size_ == 0; }
  [[nodiscard]] T *data() { return data_; }
  [[nodiscard]] const T *data() const { return data_; }
  template <std::integral I>
  [[nodiscard]] T &operator[](I i) {
    return data_[static_cast<std::size_t>(i)];
  }
  template <std::integral I>
  [[nodiscard]] const T &operator[](I i) const {
    return data_[static_cast<std::size_t>(i)];
  }
  [[nodiscard]] std::span<const T> view() const { return {data_, size_}; }
  [[nodiscard]] SheetMemory &memory() const { return *memory_; }

 private:
  SheetMemory *memory_;
  T *data_ = nullptr;
  std::size_t size_ = 0;
  std::size_t capacity_ = 0;
};

/// Bytes of text whose copy can fail.
class FallibleText {
 public:
  explicit FallibleText(SheetMemory &memory) : bytes_(memory) {}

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
  [[nodiscard]] bool Append(std::string_view text) {
    return bytes_.Append({text.data(), text.size()});
  }
  /// Makes room for `size` bytes in all, so that views stay valid while the
  /// text grows to it.
  [[nodiscard]] bool Reserve(std::size_t size) { return bytes_.Reserve(size); }
  void Clear() { bytes_.Clear(); }
  void Release() { bytes_.Release(); }
  [[nodiscard]] std::string_view view() const {
    return {bytes_.data(), bytes_.size()};
  }
  [[nodiscard]] SheetMemory &memory() const { return bytes_.memory(); }

 private:
  FallibleVector<char> bytes_;
};

/// A fixed array of `T`, built in one allocation that can fail.
template <typename T>
class FallibleArray {
 public:
  FallibleArray() = default;
  FallibleArray(const FallibleArray &) = delete;
  FallibleArray &operator=(const FallibleArray &) = delete;
  FallibleArray(FallibleArray &&other) noexcept
      : memory_(other.memory_),
        data_(std::exchange(other.data_, nullptr)),
        size_(std::exchange(other.size_, 0)) {}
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
  [[nodiscard]] bool Build(SheetMemory &memory, std::size_t size, Make make) {
    void *raw = nullptr;
    if (size != 0) {
      if (size > std::numeric_limits<std::size_t>::max() / sizeof(T)) {
        return false;
      }
      raw = memory.Allocate(size * sizeof(T));
      if (raw == nullptr) {
        return false;
      }
    }
    Destroy();
    memory_ = &memory;
    data_ = static_cast<T *>(raw);
    size_ = size;
    for (std::size_t i = 0; i < size; ++i) {
      ::new (static_cast<void *>(data_ + i)) T(make(i));
    }
    return true;
  }

  // jscpd:ignore-start (the two containers index their storage alike)
  [[nodiscard]] std::size_t size() const { return size_; }
  [[nodiscard]] T *data() { return data_; }
  template <std::integral I>
  [[nodiscard]] T &operator[](I i) {
    // NOLINTNEXTLINE(clang-analyzer-core.uninitialized.UndefReturn)
    return data_[static_cast<std::size_t>(i)];
  }
  template <std::integral I>
  [[nodiscard]] const T &operator[](I i) const {
    return data_[static_cast<std::size_t>(i)];
  }
  // jscpd:ignore-end

 private:
  void Destroy() {
    for (std::size_t i = 0; i < size_; ++i) {
      data_[i].~T();
    }
    if (memory_ != nullptr) {
      memory_->Free(data_, size_ * sizeof(T));
    }
    data_ = nullptr;
    size_ = 0;
  }

  SheetMemory *memory_ = nullptr;
  T *data_ = nullptr;
  std::size_t size_ = 0;
};

}  // namespace solibre::spreadsheet
// NOLINTEND(readability-identifier-naming,cppcoreguidelines-pro-bounds-pointer-arithmetic)

#endif  // SOLIBRE_SPREADSHEET_CORE_SHEET_MEMORY_H_
