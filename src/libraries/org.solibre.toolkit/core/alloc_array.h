// A growing array whose memory comes through a `RopeAllocator`, so that a
// failed allocation is a result, never an abort (spreadsheet R49). Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_ALLOC_ARRAY_H_
#define SOLIBRE_TOOLKIT_CORE_ALLOC_ARRAY_H_

#include <algorithm>
#include <cstddef>
#include <memory>
#include <span>
#include <type_traits>
#include <utility>

#include "scene/text_rope.h"

namespace solibre::toolkit::detail {

/// An array of `Type`, which has a noexcept move, in the memory of an
/// allocator that outlives it.
template <typename Type>
class AllocArray {
  static_assert(std::is_nothrow_move_constructible_v<Type>);
  static_assert(alignof(Type) <= alignof(std::max_align_t));

 public:
  explicit AllocArray(display::scene::RopeAllocator &allocator)
      : allocator_(&allocator) {}
  AllocArray(const AllocArray &) = delete;
  AllocArray &operator=(const AllocArray &) = delete;
  AllocArray(AllocArray &&other) noexcept
      : allocator_(other.allocator_),
        items_(std::exchange(other.items_, nullptr)),
        size_(std::exchange(other.size_, 0)),
        capacity_(std::exchange(other.capacity_, 0)) {}
  AllocArray &operator=(AllocArray &&other) noexcept {
    if (this != &other) {
      Release();
      allocator_ = other.allocator_;
      items_ = std::exchange(other.items_, nullptr);
      size_ = std::exchange(other.size_, 0);
      capacity_ = std::exchange(other.capacity_, 0);
    }
    return *this;
  }
  ~AllocArray() { Release(); }

  [[nodiscard]] std::size_t Size() const { return size_; }
  [[nodiscard]] bool Empty() const { return size_ == 0; }
  [[nodiscard]] Type &operator[](std::size_t index) { return Slot(index); }
  [[nodiscard]] const Type &operator[](std::size_t index) const {
    return Slots()[index];
  }
  [[nodiscard]] std::span<Type> Items() { return Slots().first(size_); }
  [[nodiscard]] std::span<const Type> Items() const {
    return Slots().first(size_);
  }

  /// Makes room for `count` items in all, or false, with the array as it was.
  [[nodiscard]] bool Reserve(std::size_t count) {
    if (count <= capacity_) {
      return true;
    }
    const std::size_t grown = std::max(count, capacity_ * 2);
    void *memory = allocator_->Allocate(grown * sizeof(Type));
    if (memory == nullptr) {
      return false;
    }
    const std::span<Type> fresh(static_cast<Type *>(memory), grown);
    for (std::size_t index = 0; index < size_; ++index) {
      std::construct_at(&fresh[index], std::move(Slot(index)));
      std::destroy_at(&Slot(index));
    }
    if (items_ != nullptr) {
      allocator_->Deallocate(items_, capacity_ * sizeof(Type));
    }
    items_ = fresh.data();
    capacity_ = grown;
    return true;
  }

  /// Puts `item` at `index`, shifting the later ones, in room that `Reserve`
  /// made: never fails.
  void InsertReserved(std::size_t index, Type item) {
    for (std::size_t at = size_; at > index; --at) {
      std::construct_at(&Slot(at), std::move(Slot(at - 1)));
      std::destroy_at(&Slot(at - 1));
    }
    std::construct_at(&Slot(index), std::move(item));
    ++size_;
  }

  /// Appends `item` in room that `Reserve` made: never fails.
  void PushReserved(Type item) { InsertReserved(size_, std::move(item)); }

  /// Removes the items for which `drop` says true, keeping the order.
  template <typename Drop>
  void EraseIf(Drop drop) {
    std::size_t kept = 0;
    for (std::size_t index = 0; index < size_; ++index) {
      if (!drop(Slot(index))) {
        if (kept != index) {
          std::construct_at(&Slot(kept), std::move(Slot(index)));
          std::destroy_at(&Slot(index));
        }
        ++kept;
      } else {
        std::destroy_at(&Slot(index));
      }
    }
    size_ = kept;
  }

  /// Removes every item.
  void Clear() {
    for (std::size_t index = 0; index < size_; ++index) {
      std::destroy_at(&Slot(index));
    }
    size_ = 0;
  }

 private:
  // The room, of which the first `size_` hold items.
  [[nodiscard]] std::span<Type> Slots() const { return {items_, capacity_}; }
  [[nodiscard]] Type &Slot(std::size_t index) const { return Slots()[index]; }

  void Release() {
    Clear();
    if (items_ != nullptr) {
      allocator_->Deallocate(items_, capacity_ * sizeof(Type));
    }
    items_ = nullptr;
    capacity_ = 0;
  }

  display::scene::RopeAllocator *allocator_;
  Type *items_ = nullptr;
  std::size_t size_ = 0;
  std::size_t capacity_ = 0;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_ALLOC_ARRAY_H_
