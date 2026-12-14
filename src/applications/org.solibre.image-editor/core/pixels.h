// The pixel types of Image Editor's canvas and the allocator its pixel
// blocks come from (image-editor R33, R47). Pure.
#ifndef SOLIBRE_IMAGE_EDITOR_CORE_PIXELS_H_
#define SOLIBRE_IMAGE_EDITOR_CORE_PIXELS_H_

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <utility>

namespace solibre::imageeditor {

/// One pixel: 8 bits a channel, straight (not premultiplied) alpha.
struct Rgba {
  std::uint8_t r = 0;
  std::uint8_t g = 0;
  std::uint8_t b = 0;
  std::uint8_t a = 0;
  friend bool operator==(const Rgba &, const Rgba &) = default;
};

/// An opaque color, as the toolkit's wells hold it.
struct Rgb {
  std::uint8_t r = 0;
  std::uint8_t g = 0;
  std::uint8_t b = 0;
  friend bool operator==(const Rgb &, const Rgb &) = default;
};

/// The opaque pixel of `color`.
[[nodiscard]] constexpr Rgba Opaque(Rgb color) {
  return Rgba{color.r, color.g, color.b, 255};
}

/// A pixel place: x across and y down from the canvas's top left. It may lie
/// outside the canvas.
struct PixelPoint {
  int x = 0;
  int y = 0;
  friend bool operator==(const PixelPoint &, const PixelPoint &) = default;
};

/// A rectangle of pixels; empty when `width` or `height` is 0.
struct PixelRect {
  int x = 0;
  int y = 0;
  int width = 0;
  int height = 0;
  friend bool operator==(const PixelRect &, const PixelRect &) = default;
};

/// The smallest rectangle holding both; an empty one is ignored.
[[nodiscard]] PixelRect Union(const PixelRect &a, const PixelRect &b);

/// The part of `a` inside `b`, empty when they don't meet.
[[nodiscard]] PixelRect Intersection(const PixelRect &a, const PixelRect &b);

/// An allocation that failed: nothing changed but what R33 says. `dirty` is
/// what the canvas shows differently, to redisplay.
struct NoMemory {
  std::optional<PixelRect> dirty;
};

/// Where every pixel block comes from, so tests fail allocations.
class PixelAllocator {
 public:
  PixelAllocator() = default;
  PixelAllocator(const PixelAllocator &) = delete;
  PixelAllocator &operator=(const PixelAllocator &) = delete;
  virtual ~PixelAllocator() = default;

  /// `bytes` of memory aligned for any pixel type, or null when none is left.
  [[nodiscard]] virtual void *Allocate(std::size_t bytes) = 0;
  /// Gives a block of `Allocate` back.
  virtual void Free(void *block) = 0;
};

/// The allocator of the program: malloc and free.
class MallocPixels final : public PixelAllocator {
 public:
  [[nodiscard]] void *Allocate(std::size_t bytes) override {
    return std::malloc(bytes);  // NOLINT(cppcoreguidelines-no-malloc)
  }
  void Free(void *block) override {
    std::free(block);  // NOLINT(cppcoreguidelines-no-malloc)
  }
};

/// A block of `count` trivially copyable values from a `PixelAllocator`,
/// zero filled. Moves, never copies.
template <typename T>
class Block {
 public:
  Block() = default;
  Block(const Block &) = delete;
  Block &operator=(const Block &) = delete;
  Block(Block &&other) noexcept
      : allocator_(other.allocator_),
        data_(std::exchange(other.data_, nullptr)),
        count_(std::exchange(other.count_, 0)) {}
  Block &operator=(Block &&other) noexcept {
    if (this != &other) {
      Release();
      allocator_ = other.allocator_;
      data_ = std::exchange(other.data_, nullptr);
      count_ = std::exchange(other.count_, 0);
    }
    return *this;
  }
  ~Block() { Release(); }

  /// A zero filled block, or none when `allocator` has no memory.
  [[nodiscard]] static std::optional<Block> Make(std::size_t count,
                                                 PixelAllocator &allocator) {
    void *memory = allocator.Allocate(count * sizeof(T) + 1);
    if (memory == nullptr) {
      return std::nullopt;
    }
    Block block;
    block.allocator_ = &allocator;
    block.data_ = static_cast<T *>(memory);
    block.count_ = count;
    for (std::size_t i = 0; i < count; ++i) {
      block.data_[i] = T{};
    }
    return block;
  }

  [[nodiscard]] bool Empty() const { return data_ == nullptr; }
  [[nodiscard]] std::size_t Count() const { return count_; }
  [[nodiscard]] T *Data() { return data_; }
  [[nodiscard]] const T *Data() const { return data_; }
  [[nodiscard]] T &operator[](std::size_t i) { return data_[i]; }
  [[nodiscard]] const T &operator[](std::size_t i) const { return data_[i]; }

 private:
  void Release() {
    if (data_ != nullptr) {
      allocator_->Free(data_);
      data_ = nullptr;
    }
  }

  PixelAllocator *allocator_ = nullptr;
  T *data_ = nullptr;
  std::size_t count_ = 0;
};

}  // namespace solibre::imageeditor

#endif  // SOLIBRE_IMAGE_EDITOR_CORE_PIXELS_H_
