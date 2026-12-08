#include "text_rope.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <memory>
#include <new>
#include <string_view>
#include <utility>

#if defined(__aarch64__)
#include <arm_neon.h>
#endif
#if defined(__x86_64__)
#include <cpuid.h>
#include <tmmintrin.h>
#endif

namespace solibre::display::scene {

namespace {

class HeapAllocator final : public RopeAllocator {
 public:
  void *Allocate(std::size_t bytes) override {
    return ::operator new(bytes, std::nothrow);
  }
  void Deallocate(void *memory, std::size_t bytes) override {
    ::operator delete(memory, bytes);
  }
};

}  // namespace

RopeAllocator &DefaultRopeAllocator() {
  static HeapAllocator heap;
  return heap;
}

namespace rope_detail {

// The tree is walked by recursion no deeper than its height, which an AVL
// tree keeps under 128 at any size; its nodes are made in memory the
// caller's allocator gives, and its leaves view bytes by pointer.
// NOLINTBEGIN(misc-no-recursion,cppcoreguidelines-pro-bounds-pointer-arithmetic,cppcoreguidelines-owning-memory,misc-non-private-member-variables-in-classes,cppcoreguidelines-pro-bounds-constant-array-index)

/// A leaf is at most this many bytes when it is made by merging an edit into
/// the leaf it touches, and a text copied in is cut into leaves of at most
/// `kChunk`.
constexpr std::size_t kLeafMax = std::size_t{4} * 1024;
constexpr std::size_t kChunk = std::size_t{64} * 1024;
constexpr std::size_t kLane = 16;
constexpr unsigned char kNewline = 0x0A;
constexpr std::size_t kMaxLaneRuns = 255;
constexpr std::uint8_t kContinuationMask = 0xC0;
constexpr std::uint8_t kContinuationTag = 0x80;
constexpr std::size_t kMaxBackoff = 3;

/// Bytes shared by every leaf cut from them: the header, then the bytes.
struct Block {
  std::atomic<std::uint32_t> refs{1};
  RopeAllocator *allocator = nullptr;
  std::size_t capacity = 0;
  /// What keeps the bytes of a text that was not copied.
  std::shared_ptr<const void> keeper;

  // The bytes follow the header.
  // NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast)
  [[nodiscard]] char *Bytes() { return reinterpret_cast<char *>(this + 1); }
  // NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast)
};

/// A leaf (height 0) views bytes of a block; any other node joins two.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain record that the functions of this file make and read.
struct Node {
  std::atomic<std::uint32_t> refs{1};
  std::uint32_t height = 0;
  RopeAllocator *allocator = nullptr;
  std::size_t size = 0;
  std::size_t breaks = 0;
  Node *left = nullptr;
  Node *right = nullptr;
  Block *block = nullptr;
  const char *data = nullptr;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

bool IsLeaf(const Node *node) { return node->left == nullptr; }

void Retain(Node *node) {
  if (node != nullptr) {
    node->refs.fetch_add(1, std::memory_order_relaxed);
  }
}

void ReleaseBlock(Block *block) {
  if (block->refs.fetch_sub(1, std::memory_order_acq_rel) == 1) {
    RopeAllocator *allocator = block->allocator;
    const std::size_t bytes = sizeof(Block) + block->capacity;
    block->~Block();
    allocator->Deallocate(block, bytes);
  }
}

void Release(Node *node) {
  if (node == nullptr ||
      node->refs.fetch_sub(1, std::memory_order_acq_rel) != 1) {
    return;
  }
  RopeAllocator *allocator = node->allocator;
  if (IsLeaf(node)) {
    ReleaseBlock(node->block);
  } else {
    Release(node->left);
    Release(node->right);
  }
  node->~Node();
  allocator->Deallocate(node, sizeof(Node));
}

namespace {

using Lane = unsigned char __attribute__((vector_size(kLane)));

std::size_t SizeOf(const Ref &ref) { return ref.Empty() ? 0 : ref.Get()->size; }

/// A text's height; the empty text's is -1.
std::int64_t HeightOf(const Ref &ref) {
  return ref.Empty() ? -1 : static_cast<std::int64_t>(ref.Get()->height);
}

using Made = std::expected<Ref, NoMemory>;
using Pair = std::expected<std::pair<Ref, Ref>, NoMemory>;

std::unexpected<NoMemory> Failed() { return std::unexpected(NoMemory{}); }

/// The number of line breaks in the bytes, sixteen at a time: each lane
/// counts its matches in a byte that is emptied into the total before it can
/// overflow.
std::size_t CountBreaks(const char *data, std::size_t size) {
  std::size_t count = 0;
  std::size_t at = 0;
  while (size - at >= kLane) {
    const std::size_t runs = std::min((size - at) / kLane, kMaxLaneRuns);
    Lane matches{};
    for (std::size_t run = 0; run < runs; ++run, at += kLane) {
      Lane block;
      std::memcpy(&block, data + at, kLane);
      matches -= static_cast<Lane>(block == kNewline);
    }
    for (std::size_t lane = 0; lane < kLane; ++lane) {
      count += matches[lane];
    }
  }
  for (; at < size; ++at) {
    count += static_cast<unsigned char>(data[at]) == kNewline ? 1U : 0U;
  }
  return count;
}

/// The offset of the `index`th line break of the bytes, counting from 0; the
/// bytes hold it.
std::size_t FindBreak(const char *data, std::size_t size, std::size_t index) {
  std::size_t at = 0;
  while (true) {
    const void *found = std::memchr(data + at, '\n', size - at);
    const auto position =
        static_cast<std::size_t>(static_cast<const char *>(found) - data);
    if (index == 0) {
      return position;
    }
    --index;
    at = position + 1;
  }
}

Made MakeLeaf(RopeAllocator &allocator, Block *block, const char *data,
              std::size_t size) {
  void *memory = allocator.Allocate(sizeof(Node));
  if (memory == nullptr) {
    return Failed();
  }
  Node *node = std::construct_at(static_cast<Node *>(memory));
  node->allocator = &allocator;
  node->size = size;
  node->breaks = CountBreaks(data, size);
  node->block = block;
  node->data = data;
  block->refs.fetch_add(1, std::memory_order_relaxed);
  return Ref::Adopt(node);
}

/// A block of `capacity` bytes, none yet set; null when there is no memory.
Block *MakeBlock(RopeAllocator &allocator, std::size_t capacity) {
  void *memory = allocator.Allocate(sizeof(Block) + capacity);
  if (memory == nullptr) {
    return nullptr;
  }
  Block *block = std::construct_at(static_cast<Block *>(memory));
  block->allocator = &allocator;
  block->capacity = capacity;
  return block;
}

/// A leaf of its own block holding the three pieces in order.
Made MakeOwnedLeaf(RopeAllocator &allocator, std::string_view first,
                   std::string_view second, std::string_view third) {
  const std::size_t size = first.size() + second.size() + third.size();
  Block *block = MakeBlock(allocator, size);
  if (block == nullptr) {
    return Failed();
  }
  char *bytes = block->Bytes();
  for (const std::string_view piece : {first, second, third}) {
    std::copy(piece.begin(), piece.end(), bytes);
    bytes += piece.size();
  }
  Made leaf = MakeLeaf(allocator, block, block->Bytes(), size);
  ReleaseBlock(block);
  return leaf;
}

/// The node joining two texts, which must differ by at most one in height.
Made MakeJoin(RopeAllocator &allocator, const Ref &left, const Ref &right) {
  void *memory = allocator.Allocate(sizeof(Node));
  if (memory == nullptr) {
    return Failed();
  }
  Node *node = std::construct_at(static_cast<Node *>(memory));
  node->allocator = &allocator;
  node->height =
      static_cast<std::uint32_t>(std::max(HeightOf(left), HeightOf(right)) + 1);
  node->size = SizeOf(left) + SizeOf(right);
  node->breaks = left.Get()->breaks + right.Get()->breaks;
  node->left = left.Get();
  node->right = right.Get();
  Retain(node->left);
  Retain(node->right);
  return Ref::Adopt(node);
}

Ref Left(const Ref &ref) { return Ref::Share(ref.Get()->left); }
Ref Right(const Ref &ref) { return Ref::Share(ref.Get()->right); }

/// The node joining two texts that differ by at most two in height, turned
/// as AVL trees turn so that the result is balanced.
Made Balanced(RopeAllocator &allocator, const Ref &left, const Ref &right) {
  if (HeightOf(left) > HeightOf(right) + 1) {
    const Ref inner_left = Left(left);
    const Ref inner_right = Right(left);
    if (HeightOf(inner_left) >= HeightOf(inner_right)) {
      Made lower = MakeJoin(allocator, inner_right, right);
      return lower ? MakeJoin(allocator, inner_left, *lower) : lower;
    }
    Made first = MakeJoin(allocator, Left(left), Left(inner_right));
    Made second =
        first ? MakeJoin(allocator, Right(inner_right), right) : first;
    return second ? MakeJoin(allocator, *first, *second) : second;
  }
  if (HeightOf(right) > HeightOf(left) + 1) {
    const Ref inner_left = Left(right);
    const Ref inner_right = Right(right);
    if (HeightOf(inner_right) >= HeightOf(inner_left)) {
      Made lower = MakeJoin(allocator, left, inner_left);
      return lower ? MakeJoin(allocator, *lower, inner_right) : lower;
    }
    Made first = MakeJoin(allocator, left, Left(inner_left));
    Made second =
        first ? MakeJoin(allocator, Right(inner_left), inner_right) : first;
    return second ? MakeJoin(allocator, *first, *second) : second;
  }
  return MakeJoin(allocator, left, right);
}

/// The two texts as one, in O(difference of heights).
Made Join(RopeAllocator &allocator, const Ref &left, const Ref &right) {
  if (left.Empty()) {
    return right;
  }
  if (right.Empty()) {
    return left;
  }
  if (HeightOf(left) > HeightOf(right) + 1) {
    const Made lower = Join(allocator, Right(left), right);
    return lower ? Balanced(allocator, Left(left), *lower) : lower;
  }
  if (HeightOf(right) > HeightOf(left) + 1) {
    const Made lower = Join(allocator, left, Left(right));
    return lower ? Balanced(allocator, *lower, Right(right)) : lower;
  }
  return MakeJoin(allocator, left, right);
}

Pair SplitLeaf(RopeAllocator &allocator, const Ref &leaf, std::size_t at) {
  const Node *node = leaf.Get();
  Made first = MakeLeaf(allocator, node->block, node->data, at);
  if (!first) {
    return Failed();
  }
  Made second =
      MakeLeaf(allocator, node->block, node->data + at, node->size - at);
  if (!second) {
    return Failed();
  }
  return std::pair{*first, *second};
}

/// The text cut in two at the byte `at`.
Pair Split(RopeAllocator &allocator, const Ref &text, std::size_t at) {
  if (at == 0 || text.Empty()) {
    return std::pair{Ref(), text};
  }
  if (at >= SizeOf(text)) {
    return std::pair{text, Ref()};
  }
  if (IsLeaf(text.Get())) {
    return SplitLeaf(allocator, text, at);
  }
  const Ref left = Left(text);
  const Ref right = Right(text);
  if (at == SizeOf(left)) {
    return std::pair{left, right};
  }
  if (at < SizeOf(left)) {
    const Pair cut = Split(allocator, left, at);
    if (!cut) {
      return cut;
    }
    Made rest = Join(allocator, cut->second, right);
    return rest ? Pair{std::pair{cut->first, *rest}} : Failed();
  }
  const Pair cut = Split(allocator, right, at - SizeOf(left));
  if (!cut) {
    return cut;
  }
  Made first = Join(allocator, left, cut->first);
  return first ? Pair{std::pair{*first, cut->second}} : Failed();
}

/// Where the leaf of bytes number `index` of `size` begins: the `index`th of
/// `leaves` cuts, each of about `kChunk` bytes and none inside a character.
std::size_t CutAt(std::string_view bytes, std::size_t index) {
  std::size_t cut = std::min(index * kChunk, bytes.size());
  for (std::size_t back = 0;
       back < kMaxBackoff && cut > 0 && cut < bytes.size() &&
       (static_cast<std::uint8_t>(bytes[cut]) & kContinuationMask) ==
           kContinuationTag;
       ++back) {
    --cut;
  }
  return cut;
}

/// A leaf of the piece: a view into `shared`, the block that holds it, or, with
/// no block, a copy.
Made LeafOf(RopeAllocator &allocator, Block *shared, std::string_view piece) {
  if (shared == nullptr) {
    return MakeOwnedLeaf(allocator, piece, {}, {});
  }
  return MakeLeaf(allocator, shared, piece.data(), piece.size());
}

/// The leaves from `first` up to but not including `last`, as a balanced tree.
Made BuildLeaves(RopeAllocator &allocator, Block *shared,
                 std::string_view bytes, std::size_t first, std::size_t last) {
  if (last - first == 1) {
    const std::size_t begin = CutAt(bytes, first);
    return LeafOf(allocator, shared,
                  bytes.substr(begin, CutAt(bytes, last) - begin));
  }
  const std::size_t middle = first + (last - first) / 2;
  const Made left = BuildLeaves(allocator, shared, bytes, first, middle);
  if (!left) {
    return left;
  }
  const Made right = BuildLeaves(allocator, shared, bytes, middle, last);
  return right ? MakeJoin(allocator, *left, *right) : right;
}

/// A text of the bytes, none when there are none: copies, or views into the
/// block that `shared` is.
Made BuildFrom(RopeAllocator &allocator, Block *shared,
               std::string_view bytes) {
  if (bytes.empty()) {
    return Ref();
  }
  return BuildLeaves(allocator, shared, bytes, 0,
                     (bytes.size() + kChunk - 1) / kChunk);
}

/// A text of copies of the bytes, none when there are none.
Made Build(RopeAllocator &allocator, std::string_view bytes) {
  return BuildFrom(allocator, nullptr, bytes);
}

/// A text of views into `bytes`, which `keeper` keeps alive.
Made BuildMapped(RopeAllocator &allocator, std::shared_ptr<const void> keeper,
                 std::string_view bytes) {
  if (bytes.empty()) {
    return Ref();
  }
  Block *block = MakeBlock(allocator, 0);
  if (block == nullptr) {
    return Failed();
  }
  block->keeper = std::move(keeper);
  Made text = BuildFrom(allocator, block, bytes);
  ReleaseBlock(block);
  return text;
}

/// The text with `[start, end)` of the leaf holding all of it replaced by
/// `inserted`, as one new leaf, when the leaf is small enough and what is left
/// of it isn't empty. A path of new nodes holds it. Gives no text when that
/// doesn't apply.
Made ReplaceWithin(RopeAllocator &allocator, const Ref &text, std::size_t start,
                   std::size_t end, std::string_view inserted) {
  const Node *node = text.Get();
  if (IsLeaf(node)) {
    const std::size_t result = node->size - (end - start) + inserted.size();
    if (result == 0 || result > kLeafMax) {
      return Ref();
    }
    return MakeOwnedLeaf(allocator, {node->data, start}, inserted,
                         {node->data + end, node->size - end});
  }
  const Ref left = Left(text);
  const Ref right = Right(text);
  if (end <= SizeOf(left)) {
    const Made inner = ReplaceWithin(allocator, left, start, end, inserted);
    return !inner || inner->Empty() ? inner
                                    : MakeJoin(allocator, *inner, right);
  }
  if (start >= SizeOf(left)) {
    const Made inner = ReplaceWithin(allocator, right, start - SizeOf(left),
                                     end - SizeOf(left), inserted);
    return !inner || inner->Empty() ? inner : MakeJoin(allocator, left, *inner);
  }
  return Ref();
}

/// The text with `[start, end)` replaced by `middle`.
Made ReplaceWith(RopeAllocator &allocator, const Ref &text, std::size_t start,
                 std::size_t end, const Ref &middle) {
  const Pair head = Split(allocator, text, start);
  if (!head) {
    return Failed();
  }
  const Pair tail = Split(allocator, head->second, end - start);
  if (!tail) {
    return Failed();
  }
  const Made front = Join(allocator, head->first, middle);
  return front ? Join(allocator, *front, tail->second) : front;
}

std::size_t BreaksBefore(const Node *node, std::size_t byte) {
  std::size_t breaks = 0;
  while (node != nullptr && !IsLeaf(node)) {
    if (byte <= node->left->size) {
      node = node->left;
    } else {
      breaks += node->left->breaks;
      byte -= node->left->size;
      node = node->right;
    }
  }
  return node == nullptr ? 0 : breaks + CountBreaks(node->data, byte);
}

/// The offset of the `index`th line break, which the text holds.
std::size_t BreakAt(const Node *node, std::size_t index) {
  std::size_t before = 0;
  while (!IsLeaf(node)) {
    if (index < node->left->breaks) {
      node = node->left;
    } else {
      index -= node->left->breaks;
      before += node->left->size;
      node = node->right;
    }
  }
  return before + FindBreak(node->data, node->size, index);
}

void Walk(const Node *node, std::size_t start, std::size_t end,
          void (*visit)(void *, std::string_view), void *context) {
  if (IsLeaf(node)) {
    visit(context, std::string_view(node->data + start, end - start));
    return;
  }
  const std::size_t boundary = node->left->size;
  if (start < boundary) {
    Walk(node->left, start, std::min(end, boundary), visit, context);
  }
  if (end > boundary) {
    Walk(node->right, std::max(start, boundary) - boundary, end - boundary,
         visit, context);
  }
}

/// How deep an AVL tree of any size this process can hold can be.
constexpr std::size_t kMaxDepth = 128;

/// The leaves of a text in order, as a stack of the nodes still to visit and
/// how much of the leaf on top has been taken.
class Cursor {
 public:
  explicit Cursor(const Node *root) { Push(root); }

  [[nodiscard]] bool Done() const { return top_ == 0; }
  [[nodiscard]] const Node *Top() const { return stack_[top_ - 1]; }
  [[nodiscard]] std::size_t Taken() const { return taken_; }
  [[nodiscard]] std::size_t Remaining() const { return Top()->size - taken_; }

  /// Replaces the node on top, an internal one, by its children.
  void Expand() {
    const Node *node = Top();
    --top_;
    Push(node->right);
    Push(node->left);
  }
  void Skip() {
    --top_;
    taken_ = 0;
  }
  /// Takes `count` bytes of the leaf on top.
  void Take(std::size_t count) {
    taken_ += count;
    if (taken_ == Top()->size) {
      Skip();
    }
  }

 private:
  void Push(const Node *node) { stack_[top_++] = node; }

  std::array<const Node *, kMaxDepth> stack_{};
  std::size_t top_ = 0;
  std::size_t taken_ = 0;
};

/// Moves whichever cursor has a bigger internal node on top down a level.
/// Gives false when both have leaves on top.
bool Expand(Cursor &first, Cursor &second) {
  const bool first_leaf = IsLeaf(first.Top());
  const bool second_leaf = IsLeaf(second.Top());
  if (first_leaf && second_leaf) {
    return false;
  }
  if (!first_leaf && (second_leaf || first.Top()->size >= second.Top()->size)) {
    first.Expand();
  } else {
    second.Expand();
  }
  return true;
}

bool SameBytes(const Cursor &first, const Cursor &second) {
  const std::size_t count = std::min(first.Remaining(), second.Remaining());
  return std::memcmp(first.Top()->data + first.Taken(),
                     second.Top()->data + second.Taken(), count) == 0;
}

}  // namespace
// NOLINTEND(misc-no-recursion,cppcoreguidelines-pro-bounds-pointer-arithmetic,cppcoreguidelines-owning-memory,misc-non-private-member-variables-in-classes,cppcoreguidelines-pro-bounds-constant-array-index)
}  // namespace rope_detail

namespace {

using rope_detail::Cursor;
using rope_detail::Made;

TextRope::Result Wrap(const Made &made) {
  if (!made) {
    return std::unexpected(NoMemory{});
  }
  return TextRope(*made);
}

/// Puts `start` and `end` inside a text of `size` bytes, and `end` after
/// `start`.
void Clamp(std::size_t size, std::size_t &start, std::size_t &end) {
  start = std::min(start, size);
  end = std::clamp(end, start, size);
}

}  // namespace

TextRope::Result TextRope::FromMapping(std::shared_ptr<const void> keeper,
                                       std::string_view bytes,
                                       RopeAllocator &allocator) {
  return Wrap(rope_detail::BuildMapped(allocator, std::move(keeper), bytes));
}

TextRope::Result TextRope::FromBytes(std::string_view bytes,
                                     RopeAllocator &allocator) {
  return Wrap(rope_detail::Build(allocator, bytes));
}

std::size_t TextRope::Size() const { return rope_detail::SizeOf(root_); }

std::size_t TextRope::Breaks() const {
  return root_.Empty() ? 0 : root_.Get()->breaks;
}

TextRope::Result TextRope::Replace(std::size_t start, std::size_t end,
                                   std::string_view inserted,
                                   RopeAllocator &allocator) const {
  Clamp(Size(), start, end);
  if (start == end && inserted.empty()) {
    return *this;
  }
  if (!root_.Empty()) {
    const Made merged =
        rope_detail::ReplaceWithin(allocator, root_, start, end, inserted);
    if (!merged || !merged->Empty()) {
      return Wrap(merged);
    }
  }
  const Made middle = rope_detail::Build(allocator, inserted);
  if (!middle) {
    return Wrap(middle);
  }
  return Wrap(rope_detail::ReplaceWith(allocator, root_, start, end, *middle));
}

TextRope::Result TextRope::Replace(std::size_t start, std::size_t end,
                                   const TextRope &inserted,
                                   RopeAllocator &allocator) const {
  Clamp(Size(), start, end);
  if (start == end && inserted.Size() == 0) {
    return *this;
  }
  return Wrap(
      rope_detail::ReplaceWith(allocator, root_, start, end, inserted.root_));
}

TextRope::Result TextRope::Slice(std::size_t start, std::size_t end,
                                 RopeAllocator &allocator) const {
  Clamp(Size(), start, end);
  const auto head = rope_detail::Split(allocator, root_, start);
  if (!head) {
    return std::unexpected(NoMemory{});
  }
  const auto tail = rope_detail::Split(allocator, head->second, end - start);
  if (!tail) {
    return std::unexpected(NoMemory{});
  }
  return TextRope(tail->first);
}

void TextRope::Walk(std::size_t start, std::size_t end, Visitor visit,
                    void *context) const {
  Clamp(Size(), start, end);
  if (start < end) {
    rope_detail::Walk(root_.Get(), start, end, visit, context);
  }
}

std::size_t TextRope::ParagraphStart(std::size_t index) const {
  if (index == 0) {
    return 0;
  }
  return index > Breaks() ? Size()
                          : rope_detail::BreakAt(root_.Get(), index - 1) + 1;
}

std::size_t TextRope::ParagraphEnd(std::size_t index) const {
  return index >= Breaks() ? Size() : rope_detail::BreakAt(root_.Get(), index);
}

std::size_t TextRope::ParagraphOf(std::size_t byte) const {
  return rope_detail::BreaksBefore(root_.Get(), std::min(byte, Size()));
}

bool TextRope::operator==(const TextRope &other) const {
  if (Size() != other.Size() || Breaks() != other.Breaks()) {
    return false;
  }
  if (Size() == 0) {
    return true;
  }
  Cursor first(root_.Get());
  Cursor second(other.root_.Get());
  while (!first.Done() && !second.Done()) {
    const bool lined_up = first.Taken() == 0 && second.Taken() == 0;
    if (lined_up && first.Top() == second.Top()) {
      first.Skip();
      second.Skip();
    } else if (!rope_detail::Expand(first, second)) {
      if (!rope_detail::SameBytes(first, second)) {
        return false;
      }
      const std::size_t count = std::min(first.Remaining(), second.Remaining());
      first.Take(count);
      second.Take(count);
    }
  }
  return true;
}

namespace {

// The check of a text's bytes (the spec's Definitions: valid UTF-8, no NUL).
//
// ASCII goes 16 bytes at a time. Any other block goes by a lookup validator:
// three table lookups, on the high and low nibbles of a byte and of the byte
// before it, flag every way a pair of bytes can be wrong, and the continuation
// bytes that a three or four byte lead asks for are checked from the bytes two
// and three back (the method of Keiser and Lemire, "Validating UTF-8 in less
// than one instruction per byte"). NEON and SSSE3 give the lookups in one
// instruction. The algorithm is written once over a set of vector operations,
// so a plain C++ set of them runs it on any machine, which is how it is tested
// against the reference where no vector unit speaks it.

namespace text_check {

// The standard's byte ranges and the validator's tables are the data of the
// check, and a block is read by its offsets.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-pro-bounds-pointer-arithmetic,cppcoreguidelines-pro-bounds-constant-array-index)

constexpr std::size_t kBlock = 16;
constexpr std::uint8_t kAsciiLimit = 0x80;
constexpr std::uint8_t kLowNibble = 0x0F;
constexpr std::uint8_t kThirdLead = 0xE0;
constexpr std::uint8_t kFourthLead = 0xF0;
constexpr std::uint8_t kPad = 'a';

// What a pair of bytes can be wrong by, a bit each.
constexpr std::uint8_t kTooShort = 1U << 0;      // a lead, then a lead or ASCII
constexpr std::uint8_t kTooLong = 1U << 1;       // ASCII, then a continuation
constexpr std::uint8_t kOverlong3 = 1U << 2;     // E0 80..9F
constexpr std::uint8_t kTooLarge = 1U << 3;      // F4 90.. and F5..
constexpr std::uint8_t kSurrogate = 1U << 4;     // ED A0..BF
constexpr std::uint8_t kOverlong2 = 1U << 5;     // C0, C1
constexpr std::uint8_t kTooLarge1000 = 1U << 6;  // F5.. 80..8F
constexpr std::uint8_t kOverlong4 = 1U << 6;     // F0 80..8F
constexpr std::uint8_t kTwoConts = 1U << 7;      // a continuation, then one
constexpr std::uint8_t kCarry = kTooShort | kTooLong | kTwoConts;
constexpr std::uint8_t kBig = kCarry | kTooLarge | kTooLarge1000;

using Table = std::array<std::uint8_t, kBlock>;

// By the high nibble of the first byte of a pair.
constexpr Table kFirstHigh = {
    kTooLong,
    kTooLong,
    kTooLong,
    kTooLong,
    kTooLong,
    kTooLong,
    kTooLong,
    kTooLong,
    kTwoConts,
    kTwoConts,
    kTwoConts,
    kTwoConts,
    static_cast<std::uint8_t>(kTooShort | kOverlong2),
    kTooShort,
    static_cast<std::uint8_t>(kTooShort | kOverlong3 | kSurrogate),
    static_cast<std::uint8_t>(kTooShort | kTooLarge | kTooLarge1000 |
                              kOverlong4)};

// By the low nibble of the first byte of a pair.
constexpr Table kFirstLow = {
    static_cast<std::uint8_t>(kCarry | kOverlong3 | kOverlong2 | kOverlong4),
    static_cast<std::uint8_t>(kCarry | kOverlong2),
    kCarry,
    kCarry,
    static_cast<std::uint8_t>(kCarry | kTooLarge),
    kBig,
    kBig,
    kBig,
    kBig,
    kBig,
    kBig,
    kBig,
    kBig,
    static_cast<std::uint8_t>(kBig | kSurrogate),
    kBig,
    kBig};

// By the high nibble of the second byte of a pair.
constexpr Table kSecondHigh = {
    kTooShort,
    kTooShort,
    kTooShort,
    kTooShort,
    kTooShort,
    kTooShort,
    kTooShort,
    kTooShort,
    static_cast<std::uint8_t>(kTooLong | kOverlong2 | kTwoConts | kOverlong3 |
                              kTooLarge1000 | kOverlong4),
    static_cast<std::uint8_t>(kTooLong | kOverlong2 | kTwoConts | kOverlong3 |
                              kTooLarge),
    static_cast<std::uint8_t>(kTooLong | kOverlong2 | kTwoConts | kSurrogate |
                              kTooLarge),
    static_cast<std::uint8_t>(kTooLong | kOverlong2 | kTwoConts | kSurrogate |
                              kTooLarge),
    kTooShort,
    kTooShort,
    kTooShort,
    kTooShort};

// The least bytes that start a sequence the block doesn't finish: a lead from
// C0 in the last lane, from E0 in the one before, from F0 in the one before
// that. Another lane reaches 0xFF only by a byte that is wrong wherever it is.
constexpr Table kIncomplete = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
                               0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xF0, 0xE0, 0xC0};

/// Whether the bytes are a text, a byte at a time, by the standard's table of
/// well-formed sequences read as code point ranges.
bool Scalar(const std::uint8_t *data, std::size_t size) {
  std::size_t at = 0;
  while (at < size) {
    const std::uint32_t lead = data[at];
    if (lead == 0) {
      return false;
    }
    if (lead < kAsciiLimit) {
      ++at;
      continue;
    }
    std::size_t extra = 0;
    std::uint32_t code = 0;
    std::uint32_t lowest = 0;
    if (lead >= 0xC2 && lead <= 0xDF) {
      extra = 1;
      code = lead & 0x1FU;
      lowest = 0x80;
    } else if (lead >= kThirdLead && lead <= 0xEF) {
      extra = 2;
      code = lead & 0x0FU;
      lowest = 0x800;
    } else if (lead >= kFourthLead && lead <= 0xF4) {
      extra = 3;
      code = lead & 0x07U;
      lowest = 0x10000;
    } else {
      return false;
    }
    if (size - at <= extra) {
      return false;
    }
    for (std::size_t next = 1; next <= extra; ++next) {
      const std::uint32_t byte = data[at + next];
      if ((byte & 0xC0U) != 0x80U) {
        return false;
      }
      code = (code << 6U) | (byte & 0x3FU);
    }
    if (code < lowest || code > 0x10FFFF ||
        (code >= 0xD800 && code <= 0xDFFF)) {
      return false;
    }
    at += extra + 1;
  }
  return true;
}

/// What the validator carries from one block to the next, in the vectors of
/// `Ops`.
template <typename Ops>
struct State {
  typename Ops::Vec previous;
  typename Ops::Vec error;
  typename Ops::Vec incomplete;
};

/// The lookups and tests that the validator makes of one block that isn't ASCII
/// with no NUL: the errors of its pairs, and its NUL bytes.
template <typename Ops>
[[gnu::always_inline]] inline typename Ops::Vec PairErrors(
    const typename Ops::Vec &previous, const typename Ops::Vec &block) {
  using Vec = typename Ops::Vec;
  const Vec one_back = Ops::template Behind<1>(previous, block);
  const Vec two_back = Ops::template Behind<2>(previous, block);
  const Vec three_back = Ops::template Behind<3>(previous, block);
  const Vec pairs = Ops::And(
      Ops::And(
          Ops::Lookup(Ops::Load(kFirstHigh.data()), Ops::ShiftHigh(one_back)),
          Ops::Lookup(Ops::Load(kFirstLow.data()),
                      Ops::And(one_back, Ops::Splat(kLowNibble)))),
      Ops::Lookup(Ops::Load(kSecondHigh.data()), Ops::ShiftHigh(block)));
  const Vec must_continue =
      Ops::And(Ops::Or(Ops::AtLeast(two_back, Ops::Splat(kThirdLead)),
                       Ops::AtLeast(three_back, Ops::Splat(kFourthLead))),
               Ops::Splat(kAsciiLimit));
  return Ops::Or(Ops::Xor(pairs, must_continue), Ops::EqualsZero(block));
}

/// Takes the next block into the state.
template <typename Ops>
[[gnu::always_inline]] inline void Step(State<Ops> &state,
                                        const typename Ops::Vec &block) {
  using Vec = typename Ops::Vec;
  // A block is plain when no byte has its high bit set and none is a NUL: the
  // two are tested in one vector.
  const Vec odd =
      Ops::Or(Ops::And(block, Ops::Splat(kAsciiLimit)), Ops::EqualsZero(block));
  if (Ops::IsZero(odd)) {
    state.error = Ops::Or(state.error, state.incomplete);
    state.incomplete = Ops::Splat(0);
  } else {
    state.error = Ops::Or(state.error, PairErrors<Ops>(state.previous, block));
    state.incomplete = Ops::AtLeast(block, Ops::Load(kIncomplete.data()));
  }
  state.previous = block;
}

/// Whether the bytes are a text, by the lookup validator over `Ops`.
template <typename Ops>
[[gnu::always_inline]] inline bool Lookup(const std::uint8_t *data,
                                          std::size_t size) {
  State<Ops> state{Ops::Splat(0), Ops::Splat(0), Ops::Splat(0)};
  std::size_t at = 0;
  for (; at + kBlock <= size; at += kBlock) {
    Step<Ops>(state, Ops::Load(data + at));
  }
  if (at < size) {
    // The tail goes as a block padded with ASCII, which makes a sequence it
    // leaves unfinished the error that a lead followed by ASCII is.
    std::array<std::uint8_t, kBlock> padded{};
    padded.fill(kPad);
    std::copy(data + at, data + size, padded.begin());
    Step<Ops>(state, Ops::Load(padded.data()));
    state.incomplete = Ops::Splat(0);
  }
  return Ops::IsZero(Ops::Or(state.error, state.incomplete));
}

/// The vector operations in plain C++, which run on any machine.
struct PlainOps {
  using Vec = std::array<std::uint8_t, kBlock>;

  static Vec Load(const std::uint8_t *bytes) {
    Vec vec{};
    std::copy(bytes, bytes + kBlock, vec.begin());
    return vec;
  }
  static Vec Splat(std::uint8_t byte) {
    Vec vec{};
    vec.fill(byte);
    return vec;
  }
  template <typename Lane>
  static Vec Each(const Vec &first, const Vec &second, Lane lane) {
    Vec vec{};
    for (std::size_t i = 0; i < kBlock; ++i) {
      vec[i] = lane(first[i], second[i]);
    }
    return vec;
  }
  static Vec And(const Vec &first, const Vec &second) {
    return Each(first, second, [](std::uint8_t a, std::uint8_t b) {
      return static_cast<std::uint8_t>(a & b);
    });
  }
  static Vec Or(const Vec &first, const Vec &second) {
    return Each(first, second, [](std::uint8_t a, std::uint8_t b) {
      return static_cast<std::uint8_t>(a | b);
    });
  }
  static Vec Xor(const Vec &first, const Vec &second) {
    return Each(first, second, [](std::uint8_t a, std::uint8_t b) {
      return static_cast<std::uint8_t>(a ^ b);
    });
  }
  static Vec ShiftHigh(const Vec &vec) {
    return Each(vec, vec, [](std::uint8_t a, std::uint8_t) {
      return static_cast<std::uint8_t>(a >> 4U);
    });
  }
  /// The byte of `table` that each lane of `index`, 0 to 15, names.
  static Vec Lookup(const Vec &table, const Vec &index) {
    return Each(table, index, [&table](std::uint8_t, std::uint8_t at) {
      return table[at & kLowNibble];
    });
  }
  /// The lanes shifted up by `count`, filled from the end of `previous`.
  template <std::size_t Count>
  static Vec Behind(const Vec &previous, const Vec &block) {
    Vec vec{};
    for (std::size_t i = 0; i < kBlock; ++i) {
      vec[i] = i < Count ? previous[kBlock - Count + i] : block[i - Count];
    }
    return vec;
  }
  /// 0xFF in each lane of `vec` that is at least the lane of `least`.
  static Vec AtLeast(const Vec &vec, const Vec &least) {
    return Each(vec, least, [](std::uint8_t a, std::uint8_t b) {
      return static_cast<std::uint8_t>(a >= b ? 0xFF : 0);
    });
  }
  static Vec EqualsZero(const Vec &vec) {
    return Each(vec, vec, [](std::uint8_t a, std::uint8_t) {
      return static_cast<std::uint8_t>(a == 0 ? 0xFF : 0);
    });
  }
  static bool IsZero(const Vec &vec) {
    return std::ranges::all_of(vec, [](std::uint8_t a) { return a == 0; });
  }
};

// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-pro-bounds-pointer-arithmetic,cppcoreguidelines-pro-bounds-constant-array-index)

}  // namespace text_check

namespace text_check {

#if defined(__aarch64__)

constexpr bool kHasNeon = true;

/// The vector operations on NEON, which every aarch64 machine has.
struct NeonOps {
  using Vec = uint8x16_t;

  static Vec Load(const std::uint8_t *bytes) { return vld1q_u8(bytes); }
  static Vec Splat(std::uint8_t byte) { return vdupq_n_u8(byte); }
  static Vec And(Vec first, Vec second) { return vandq_u8(first, second); }
  static Vec Or(Vec first, Vec second) { return vorrq_u8(first, second); }
  static Vec Xor(Vec first, Vec second) { return veorq_u8(first, second); }
  static Vec ShiftHigh(Vec vec) { return vshrq_n_u8(vec, 4); }
  static Vec Lookup(Vec table, Vec index) { return vqtbl1q_u8(table, index); }
  template <int Count>
  static Vec Behind(Vec previous, Vec block) {
    return vextq_u8(previous, block, 16 - Count);
  }
  static Vec AtLeast(Vec vec, Vec least) { return vcgeq_u8(vec, least); }
  static Vec EqualsZero(Vec vec) { return vceqzq_u8(vec); }
  static bool IsZero(Vec vec) { return vmaxvq_u8(vec) == 0; }
};

bool Neon(const std::uint8_t *data, std::size_t size) {
  return Lookup<NeonOps>(data, size);
}

#else

constexpr bool kHasNeon = false;

bool Neon([[maybe_unused]] const std::uint8_t *data,
          [[maybe_unused]] std::size_t size) {
  return false;
}

#endif  // __aarch64__

#if defined(__x86_64__)

// The image is built for the SSE2 baseline, so what uses SSSE3 says so, and the
// check runs it only on a CPU whose CPUID has the feature.
#pragma clang attribute push(__attribute__((target("ssse3"))), \
                             apply_to = function)

/// The vector operations on SSSE3's `pshufb`.
struct Ssse3Ops {
  using Vec = __m128i;

  static Vec Load(const std::uint8_t *bytes) {
    return _mm_loadu_si128(reinterpret_cast<const __m128i *>(bytes));
  }
  static Vec Splat(std::uint8_t byte) {
    return _mm_set1_epi8(static_cast<char>(byte));
  }
  static Vec And(Vec first, Vec second) { return _mm_and_si128(first, second); }
  static Vec Or(Vec first, Vec second) { return _mm_or_si128(first, second); }
  static Vec Xor(Vec first, Vec second) { return _mm_xor_si128(first, second); }
  static Vec ShiftHigh(Vec vec) {
    return _mm_and_si128(_mm_srli_epi16(vec, 4), _mm_set1_epi8(0x0F));
  }
  static Vec Lookup(Vec table, Vec index) {
    return _mm_shuffle_epi8(table, index);
  }
  template <int Count>
  static Vec Behind(Vec previous, Vec block) {
    return _mm_alignr_epi8(block, previous, 16 - Count);
  }
  static Vec AtLeast(Vec vec, Vec least) {
    return _mm_cmpeq_epi8(_mm_max_epu8(vec, least), vec);
  }
  static Vec EqualsZero(Vec vec) {
    return _mm_cmpeq_epi8(vec, _mm_setzero_si128());
  }
  static bool IsZero(Vec vec) {
    return _mm_movemask_epi8(EqualsZero(vec)) == 0xFFFF;
  }
};

bool Ssse3(const std::uint8_t *data, std::size_t size) {
  return Lookup<Ssse3Ops>(data, size);
}

#pragma clang attribute pop

/// Whether this CPU has SSSE3, by its CPUID.
bool HasSsse3() {
  unsigned eax = 0;
  unsigned ebx = 0;
  unsigned ecx = 0;
  unsigned edx = 0;
  return __get_cpuid(1, &eax, &ebx, &ecx, &edx) != 0 && (ecx & bit_SSSE3) != 0;
}

#else

bool HasSsse3() { return false; }

bool Ssse3([[maybe_unused]] const std::uint8_t *data,
           [[maybe_unused]] std::size_t size) {
  return false;
}

#endif  // __x86_64__

}  // namespace text_check

}  // namespace

namespace {

/// The quickest path this machine runs.
TextCheckPath BestTextCheck() {
  for (const TextCheckPath path :
       {TextCheckPath::kNeon, TextCheckPath::kSsse3}) {
    if (TextCheckRuns(path)) {
      return path;
    }
  }
  return TextCheckPath::kScalar;
}

// Chosen when the program starts, not at the first check: a function-local
// static would ask the C++ runtime for the thread's id the first time it runs,
// with a call the sandboxed worker's allow-list does not hold.
const TextCheckPath kBestCheck = BestTextCheck();

}  // namespace

bool TextCheckRuns(TextCheckPath path) {
  switch (path) {
    case TextCheckPath::kScalar:
    case TextCheckPath::kPlainLookup:
      return true;
    case TextCheckPath::kNeon:
      return text_check::kHasNeon;
    case TextCheckPath::kSsse3:
      return text_check::HasSsse3();
  }
  return false;
}

bool IsText(std::string_view bytes, TextCheckPath path) {
  if (!TextCheckRuns(path)) {
    return false;
  }
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  const auto *data = reinterpret_cast<const std::uint8_t *>(bytes.data());
  switch (path) {
    case TextCheckPath::kScalar:
      return text_check::Scalar(data, bytes.size());
    case TextCheckPath::kPlainLookup:
      return text_check::Lookup<text_check::PlainOps>(data, bytes.size());
    case TextCheckPath::kNeon:
      return text_check::Neon(data, bytes.size());
    case TextCheckPath::kSsse3:
      return text_check::Ssse3(data, bytes.size());
  }
  return false;
}

bool IsText(std::string_view bytes) { return IsText(bytes, kBestCheck); }

}  // namespace solibre::display::scene
