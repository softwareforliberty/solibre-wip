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

#include "text_lines.h"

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
constexpr unsigned char kReturn = 0x0D;
/// LF, VT, FF and CR are the four bytes from here.
constexpr unsigned char kFirstBreak = 0x0A;
constexpr unsigned char kBreakRange = 4;
/// NEL is C2 85; LS and PS are E2 80 A8 and E2 80 A9.
constexpr unsigned char kNelLead = 0xC2;
constexpr unsigned char kNelTail = 0x85;
constexpr unsigned char kSeparatorLead = 0xE2;
constexpr unsigned char kSeparatorMid = 0x80;
constexpr unsigned char kSeparatorTail = 0xA8;
constexpr unsigned char kSeparatorTailMask = 0xFE;
/// How many bytes after a byte the sums look at: two.
constexpr std::size_t kLookAhead = 2;
constexpr std::size_t kMaxLaneRuns = 255;
constexpr std::uint8_t kContinuationMask = 0xC0;
constexpr std::uint8_t kContinuationTag = 0x80;
constexpr std::size_t kMaxBackoff = 3;

// Of what this namespace holds, only Node, Retain and Release are named in
// the header.
namespace {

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

}  // namespace

/// A leaf (height 0) views bytes of a block; any other node joins two.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain record that the functions of this file make and read.
struct Node {
  std::atomic<std::uint32_t> refs{1};
  std::uint32_t height = 0;
  RopeAllocator *allocator = nullptr;
  std::size_t size = 0;
  std::size_t breaks = 0;
  /// The code points, the line breaks (a CR LF two, the CR and the LF) and
  /// the CR LF pairs inside the node, and its first and last bytes, by which
  /// a join finds a pair across its seam (toolkit-polish R44).
  std::size_t points = 0;
  std::size_t seps = 0;
  std::size_t pairs = 0;
  unsigned char first = 0;
  unsigned char last = 0;
  Node *left = nullptr;
  Node *right = nullptr;
  Block *block = nullptr;
  const char *data = nullptr;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

namespace {

bool IsLeaf(const Node *node) { return node->left == nullptr; }

void ReleaseBlock(Block *block) {
  if (block->refs.fetch_sub(1, std::memory_order_acq_rel) == 1) {
    RopeAllocator *allocator = block->allocator;
    const std::size_t bytes = sizeof(Block) + block->capacity;
    block->~Block();
    allocator->Deallocate(block, bytes);
  }
}

}  // namespace

void Retain(Node *node) {
  if (node != nullptr) {
    node->refs.fetch_add(1, std::memory_order_relaxed);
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

/// What a run of bytes holds, as a node sums it: its U+000A, its code points,
/// its line breaks (a CR LF two) and its CR LF pairs.
struct Tally {
  std::size_t breaks = 0;
  std::size_t points = 0;
  std::size_t seps = 0;
  std::size_t pairs = 0;
};

/// The lanes' matches of sixteen bytes at a time, each emptied into the total
/// before it can overflow.
struct LaneTotals {
  Lane continuations{};
  Lane newlines{};
  Lane seps{};
  Lane pairs{};

  void Add(const char *data) {
    Lane here;
    Lane next;
    Lane after;
    std::memcpy(&here, data, kLane);
    std::memcpy(&next, data + 1, kLane);
    std::memcpy(&after, data + kLookAhead, kLane);
    continuations -=
        static_cast<Lane>((here & kContinuationMask) == kContinuationTag);
    newlines -= static_cast<Lane>(here == kNewline);
    seps -= static_cast<Lane>((here - kFirstBreak) < kBreakRange);
    seps -= static_cast<Lane>((here == kNelLead) & (next == kNelTail));
    seps -=
        static_cast<Lane>((here == kSeparatorLead) & (next == kSeparatorMid) &
                          ((after & kSeparatorTailMask) == kSeparatorTail));
    pairs -= static_cast<Lane>((here == kReturn) & (next == kNewline));
  }
};

/// The sums of the bytes from `at`, one byte at a time, looking at the two
/// after it as far as they are there: the same counts as the lanes'.
struct Trio {
  unsigned char here = 0;
  unsigned char next = 0;
  unsigned char after = 0;
};

/// Whether a line break of one byte, a NEL or an LS or PS starts at `bytes`.
bool IsSeparator(const Trio &bytes) {
  return static_cast<unsigned char>(bytes.here - kFirstBreak) < kBreakRange ||
         (bytes.here == kNelLead && bytes.next == kNelTail) ||
         (bytes.here == kSeparatorLead && bytes.next == kSeparatorMid &&
          (bytes.after & kSeparatorTailMask) == kSeparatorTail);
}

/// Adds what starts at `at` to `tally`, whose `points` counts continuation
/// bytes until `TallyOf` turns it into code points.
void TallyByte(const char *data, std::size_t size, std::size_t at,
               Tally &tally) {
  const auto at_or_zero = [&](std::size_t index) {
    return index < size ? static_cast<unsigned char>(data[index])
                        : static_cast<unsigned char>(0);
  };
  const Trio bytes{.here = at_or_zero(at),
                   .next = at_or_zero(at + 1),
                   .after = at_or_zero(at + kLookAhead)};
  tally.points +=
      (bytes.here & kContinuationMask) == kContinuationTag ? 1U : 0U;
  tally.breaks += bytes.here == kNewline ? 1U : 0U;
  tally.seps += IsSeparator(bytes) ? 1U : 0U;
  tally.pairs += bytes.here == kReturn && bytes.next == kNewline ? 1U : 0U;
}

/// The U+000A, code points, line breaks and CR LF pairs of the bytes, sixteen
/// at a time while two bytes lie after them, which a break of three bytes
/// needs to be seen whole.
Tally TallyOf(const char *data, std::size_t size) {
  Tally tally;
  std::size_t at = 0;
  while (size >= at + kLane + kLookAhead) {
    const std::size_t runs =
        std::min((size - at - kLookAhead) / kLane, kMaxLaneRuns);
    LaneTotals totals;
    for (std::size_t run = 0; run < runs; ++run, at += kLane) {
      totals.Add(data + at);
    }
    for (std::size_t lane = 0; lane < kLane; ++lane) {
      tally.points += totals.continuations[lane];
      tally.breaks += totals.newlines[lane];
      tally.seps += totals.seps[lane];
      tally.pairs += totals.pairs[lane];
    }
  }
  for (; at < size; ++at) {
    TallyByte(data, size, at, tally);
  }
  tally.points = size - tally.points;
  return tally;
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

/// A node of `allocator`'s, nothing yet set; null when there is no memory.
Node *NewNode(RopeAllocator &allocator) {
  void *memory = allocator.Allocate(sizeof(Node));
  if (memory == nullptr) {
    return nullptr;
  }
  Node *node = std::construct_at(static_cast<Node *>(memory));
  node->allocator = &allocator;
  return node;
}

/// A leaf viewing the bytes of `block`, which `tally` sums.
Made MakeLeaf(RopeAllocator &allocator, Block *block, const char *data,
              std::size_t size, const Tally &tally) {
  Node *node = NewNode(allocator);
  if (node == nullptr) {
    return Failed();
  }
  node->size = size;
  node->breaks = tally.breaks;
  node->points = tally.points;
  node->seps = tally.seps;
  node->pairs = tally.pairs;
  node->first = size == 0 ? 0 : static_cast<unsigned char>(data[0]);
  node->last = size == 0 ? 0 : static_cast<unsigned char>(data[size - 1]);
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
    std::ranges::copy(piece, bytes);
    bytes += piece.size();
  }
  Made leaf = MakeLeaf(allocator, block, block->Bytes(), size,
                       TallyOf(block->Bytes(), size));
  ReleaseBlock(block);
  return leaf;
}

/// The node joining two texts, which must differ by at most one in height.
Made MakeJoin(RopeAllocator &allocator, const Ref &left, const Ref &right) {
  Node *node = NewNode(allocator);
  if (node == nullptr) {
    return Failed();
  }
  node->height =
      static_cast<std::uint32_t>(std::max(HeightOf(left), HeightOf(right)) + 1);
  node->size = SizeOf(left) + SizeOf(right);
  node->breaks = left.Get()->breaks + right.Get()->breaks;
  node->points = left.Get()->points + right.Get()->points;
  node->seps = left.Get()->seps + right.Get()->seps;
  node->pairs =
      left.Get()->pairs + right.Get()->pairs +
      (left.Get()->last == kReturn && right.Get()->first == kNewline ? 1 : 0);
  node->first = left.Get()->first;
  node->last = right.Get()->last;
  node->left = left.Get();
  node->right = right.Get();
  Retain(node->left);
  Retain(node->right);
  return Ref::Adopt(node);
}

Ref Left(const Ref &ref) { return Ref::Share(ref.Get()->left); }
Ref Right(const Ref &ref) { return Ref::Share(ref.Get()->right); }

/// The node joining `left` and `right` when `left` is two taller: its
/// children are turned to bring `right` in, as AVL trees turn.
Made TurnedRight(RopeAllocator &allocator, const Ref &left, const Ref &right) {
  const Ref inner_left = Left(left);
  const Ref inner_right = Right(left);
  if (HeightOf(inner_left) >= HeightOf(inner_right)) {
    Made lower = MakeJoin(allocator, inner_right, right);
    return lower ? MakeJoin(allocator, inner_left, *lower) : lower;
  }
  Made first = MakeJoin(allocator, Left(left), Left(inner_right));
  Made second = first ? MakeJoin(allocator, Right(inner_right), right) : first;
  return second ? MakeJoin(allocator, *first, *second) : second;
}

/// The node joining `left` and `right` when `right` is two taller: its
/// children are turned to bring `left` in, as AVL trees turn.
Made TurnedLeft(RopeAllocator &allocator, const Ref &left, const Ref &right) {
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

/// The node joining two texts that differ by at most two in height, turned
/// as AVL trees turn so that the result is balanced.
Made Balanced(RopeAllocator &allocator, const Ref &left, const Ref &right) {
  if (HeightOf(left) > HeightOf(right) + 1) {
    return TurnedRight(allocator, left, right);
  }
  if (HeightOf(right) > HeightOf(left) + 1) {
    return TurnedLeft(allocator, left, right);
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
  // Only the first half is summed: the second is what the leaf held less it,
  // and less a CR LF the cut falls inside, which neither half holds.
  const Tally head = TallyOf(node->data, at);
  Tally rest;
  rest.breaks = node->breaks - head.breaks;
  rest.points = node->points - head.points;
  rest.seps = node->seps - head.seps;
  rest.pairs = node->pairs - head.pairs -
               (static_cast<unsigned char>(node->data[at - 1]) == kReturn &&
                        static_cast<unsigned char>(node->data[at]) == kNewline
                    ? 1
                    : 0);
  Made first = MakeLeaf(allocator, node->block, node->data, at, head);
  if (!first) {
    return Failed();
  }
  Made second =
      MakeLeaf(allocator, node->block, node->data + at, node->size - at, rest);
  if (!second) {
    return Failed();
  }
  return std::pair{*first, *second};
}

Pair Split(RopeAllocator &allocator, const Ref &text, std::size_t at);

/// The join of `left` and `right` cut in two at the byte `at` of `left`.
Pair SplitInLeft(RopeAllocator &allocator, const Ref &left, const Ref &right,
                 std::size_t at) {
  const Pair cut = Split(allocator, left, at);
  if (!cut) {
    return cut;
  }
  Made rest = Join(allocator, cut->second, right);
  return rest ? Pair{std::pair{cut->first, *rest}} : Failed();
}

/// The join of `left` and `right` cut in two at the byte `at` of `right`.
Pair SplitInRight(RopeAllocator &allocator, const Ref &left, const Ref &right,
                  std::size_t at) {
  const Pair cut = Split(allocator, right, at);
  if (!cut) {
    return cut;
  }
  Made first = Join(allocator, left, cut->first);
  return first ? Pair{std::pair{*first, cut->second}} : Failed();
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
  return at < SizeOf(left)
             ? SplitInLeft(allocator, left, right, at)
             : SplitInRight(allocator, left, right, at - SizeOf(left));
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
  return MakeLeaf(allocator, shared, piece.data(), piece.size(),
                  TallyOf(piece.data(), piece.size()));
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

/// Whether a CR LF pair has its CR last in `left` and its LF first in `right`.
bool PairAcross(const Node *left, const Node *right) {
  return left->last == kReturn && right->first == kNewline;
}

/// What the first `byte` bytes of the text hold, by one descent and one scan
/// of the leaf it ends in; a CR LF cut by `byte` is no pair.
Tally TallyBefore(const Node *node, std::size_t byte) {
  Tally tally;
  while (node != nullptr && !IsLeaf(node)) {
    if (byte <= node->left->size) {
      node = node->left;
      continue;
    }
    tally.points += node->left->points;
    tally.seps += node->left->seps;
    tally.pairs +=
        node->left->pairs + (PairAcross(node->left, node->right) ? 1 : 0);
    byte -= node->left->size;
    node = node->right;
  }
  if (node != nullptr) {
    const Tally within = TallyOf(node->data, byte);
    tally.points += within.points;
    tally.seps += within.seps;
    tally.pairs += within.pairs;
  }
  return tally;
}

/// The offset after the `index`th line break of the leaf, counting from 1, a
/// CR LF one; the leaf holds it, or a CR at its end whose LF starts the next.
std::size_t LeafBreakEnd(const Node *leaf, std::size_t index) {
  std::size_t at = 0;
  while (at < leaf->size) {
    const auto byte = static_cast<unsigned char>(leaf->data[at]);
    const bool may_break =
        static_cast<unsigned char>(byte - kFirstBreak) < kBreakRange ||
        byte == kNelLead || byte == kSeparatorLead;
    const std::size_t length =
        may_break
            ? BreakLengthAt(std::string_view(leaf->data + at, leaf->size - at))
            : 0;
    at += length == 0 ? 1 : length;
    if (length != 0 && --index == 0) {
      return at;
    }
  }
  return leaf->size;
}

/// The offset after the `index`th line break, counting from 1, a CR LF one;
/// the text holds it. A CR that ends a leaf and its LF that starts the next
/// are one break the caller finishes.
std::size_t LineBreakEnd(const Node *node, std::size_t index) {
  std::size_t before = 0;
  while (!IsLeaf(node)) {
    const std::size_t lines = node->left->seps - node->left->pairs;
    if (index <= lines) {
      node = node->left;
      continue;
    }
    // The LF of a pair across the seam is the right's first break, which the
    // left's CR has counted already.
    index = index - lines + (PairAcross(node->left, node->right) ? 1 : 0);
    before += node->left->size;
    node = node->right;
  }
  return before + LeafBreakEnd(node, index);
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

/// Moves both cursors past what they hold alike: nodes shared as they are, or
/// the bytes the two tops have in common. Gives false when those differ.
bool SameStep(Cursor &first, Cursor &second) {
  const bool lined_up = first.Taken() == 0 && second.Taken() == 0;
  if (lined_up && first.Top() == second.Top()) {
    first.Skip();
    second.Skip();
    return true;
  }
  if (Expand(first, second)) {
    return true;
  }
  if (!SameBytes(first, second)) {
    return false;
  }
  const std::size_t count = std::min(first.Remaining(), second.Remaining());
  first.Take(count);
  second.Take(count);
  return true;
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

unsigned char TextRope::ByteAt(std::size_t index) const {
  unsigned char byte = 0;
  if (index < Size()) {
    ForEachChunk(index, index + 1, [&byte](std::string_view piece) {
      byte = static_cast<unsigned char>(piece.front());
    });
  }
  return byte;
}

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

std::size_t TextRope::LineBreaks() const {
  return root_.Empty() ? 0 : root_.Get()->seps - root_.Get()->pairs;
}

std::size_t TextRope::Lines() const { return LineBreaks() + 1; }

namespace {

/// Whether `byte` is between the CR and the LF of a pair of `text`.
bool InsidePair(const TextRope &text, std::size_t byte) {
  return byte > 0 && byte < text.Size() &&
         text.ByteAt(byte - 1) == rope_detail::kReturn &&
         text.ByteAt(byte) == rope_detail::kNewline;
}

}  // namespace

std::size_t TextRope::LineOf(std::size_t byte) const {
  if (root_.Empty()) {
    return 0;
  }
  byte = std::min(byte, Size());
  const rope_detail::Tally before = rope_detail::TallyBefore(root_.Get(), byte);
  return before.seps - before.pairs - (InsidePair(*this, byte) ? 1 : 0);
}

std::size_t TextRope::LineStart(std::size_t line) const {
  if (line == 0 || root_.Empty()) {
    return 0;
  }
  if (line > LineBreaks()) {
    return Size();
  }
  const std::size_t end = rope_detail::LineBreakEnd(root_.Get(), line);
  return InsidePair(*this, end) ? end + 1 : end;
}

std::size_t TextRope::CodePoints(std::size_t start, std::size_t end) const {
  Clamp(Size(), start, end);
  if (start == end) {
    return 0;
  }
  const rope_detail::Tally to = rope_detail::TallyBefore(root_.Get(), end);
  const rope_detail::Tally from = rope_detail::TallyBefore(root_.Get(), start);
  // A pair is one point; the one `start` cuts has only its LF in the range.
  const std::size_t pairs =
      to.pairs - from.pairs - (InsidePair(*this, start) ? 1 : 0);
  return to.points - from.points - pairs;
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
    if (!rope_detail::SameStep(first, second)) {
      return false;
    }
  }
  return true;
}

}  // namespace solibre::display::scene
