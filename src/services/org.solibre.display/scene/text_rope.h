// A text area's text as a persistent balanced tree of immutable UTF-8 chunks
// (ADR 0011): a value is a pointer to a shared root, so a copy is O(1), each
// node sums its bytes and line breaks, and an edit makes a new root that shares
// every node it doesn't touch, so an edit, a paragraph's start and a range's
// end cost O(log n) in the text's size. Every allocation goes through the
// `RopeAllocator` the caller gives, and one that fails leaves the text as it
// was. Pure.
#ifndef SOLIBRE_DISPLAY_SCENE_TEXT_ROPE_H_
#define SOLIBRE_DISPLAY_SCENE_TEXT_ROPE_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <string_view>
#include <type_traits>
#include <utility>

namespace solibre::display::scene {

/// What a rope operation gives when its allocator has no memory: the text it
/// was asked to change is unchanged.
struct NoMemory {
  friend bool operator==(NoMemory, NoMemory) = default;
};

/// Where a rope's nodes and copied bytes come from. It outlives every rope
/// made through it.
class RopeAllocator {
 public:
  RopeAllocator() = default;
  RopeAllocator(const RopeAllocator &) = delete;
  RopeAllocator &operator=(const RopeAllocator &) = delete;
  RopeAllocator(RopeAllocator &&) = delete;
  RopeAllocator &operator=(RopeAllocator &&) = delete;
  virtual ~RopeAllocator() = default;

  /// `bytes` of memory suited to any object, or null when there is none.
  [[nodiscard]] virtual void *Allocate(std::size_t bytes) = 0;
  /// Gives back what `Allocate` gave for `bytes`.
  virtual void Deallocate(void *memory, std::size_t bytes) = 0;
};

/// The process's heap, which gives null when it is out of memory.
[[nodiscard]] RopeAllocator &DefaultRopeAllocator();

namespace rope_detail {

struct Node;
/// Counts one more reference to `node`, which may be null.
void Retain(Node *node);
/// Drops one reference to `node`, which may be null, freeing it with its last.
void Release(Node *node);

/// An owning pointer to a node, or none for the empty text.
class Ref {
 public:
  Ref() = default;
  Ref(const Ref &other) : node_(other.node_) { Retain(node_); }
  Ref(Ref &&other) noexcept : node_(std::exchange(other.node_, nullptr)) {}
  Ref &operator=(const Ref &other) {
    Ref copy(other);
    std::swap(node_, copy.node_);
    return *this;
  }
  Ref &operator=(Ref &&other) noexcept {
    std::swap(node_, other.node_);
    return *this;
  }
  ~Ref() { Release(node_); }

  /// Takes the one reference a new node starts with.
  [[nodiscard]] static Ref Adopt(Node *node) {
    Ref ref;
    ref.node_ = node;
    return ref;
  }
  /// Shares `node`, which the caller keeps its own reference to.
  [[nodiscard]] static Ref Share(Node *node) {
    Retain(node);
    return Adopt(node);
  }

  [[nodiscard]] Node *Get() const { return node_; }
  [[nodiscard]] bool Empty() const { return node_ == nullptr; }

 private:
  Node *node_ = nullptr;
};

}  // namespace rope_detail

/// A text. Arguments that are byte offsets are clamped to the text, and an
/// end before its start is taken as the start.
class TextRope {
 public:
  using Result = std::expected<TextRope, NoMemory>;

  /// The empty text.
  TextRope() = default;
  /// The text a tree holds; for this file's functions that build one.
  explicit TextRope(rope_detail::Ref root) : root_(std::move(root)) {}

  /// A text of the bytes, which `keeper` keeps alive, such as a mapping: no
  /// byte is copied, and the bytes are not checked for being text.
  [[nodiscard]] static Result FromMapping(
      std::shared_ptr<const void> keeper, std::string_view bytes,
      RopeAllocator &allocator = DefaultRopeAllocator());

  /// A copy of `bytes`, which are not checked for being text.
  [[nodiscard]] static Result FromBytes(
      std::string_view bytes,
      RopeAllocator &allocator = DefaultRopeAllocator());

  [[nodiscard]] std::size_t Size() const;
  /// The number of U+000A in the text.
  [[nodiscard]] std::size_t Breaks() const;

  /// The text with `[start, end)` replaced by `inserted`.
  [[nodiscard]] Result Replace(
      std::size_t start, std::size_t end, std::string_view inserted,
      RopeAllocator &allocator = DefaultRopeAllocator()) const;
  /// The same, the inserted text another rope, which is shared, not copied.
  [[nodiscard]] Result Replace(
      std::size_t start, std::size_t end, const TextRope &inserted,
      RopeAllocator &allocator = DefaultRopeAllocator()) const;

  /// The bytes `[start, end)` as a text of their own, sharing what it can.
  [[nodiscard]] Result Slice(
      std::size_t start, std::size_t end,
      RopeAllocator &allocator = DefaultRopeAllocator()) const;

  /// The byte at `index`, or 0 at or past the end; it copies nothing.
  [[nodiscard]] unsigned char ByteAt(std::size_t index) const;

  /// Calls `visit(std::string_view)` for each chunk's part inside
  /// `[start, end)`, in order, none of them empty.
  template <typename Visit>
  void ForEachChunk(std::size_t start, std::size_t end, Visit visit) const {
    Walk(
        start, end,
        [](void *context, std::string_view piece) {
          (*static_cast<Visit *>(context))(piece);
        },
        static_cast<void *>(std::addressof(visit)));
  }

  /// The text's line breaks, a CR LF one: LF, CR, VT, FF, NEL, LS and PS,
  /// as `text_lines.h` says. `Lines()` is one more, the last line possibly
  /// empty. Each is summed in the nodes, so none reads the text.
  [[nodiscard]] std::size_t LineBreaks() const;
  [[nodiscard]] std::size_t Lines() const;
  /// The line holding `byte`, from 0: the breaks before it.
  [[nodiscard]] std::size_t LineOf(std::size_t byte) const;
  /// The first byte of line `line`, from 0; `Size()` for a line past the last.
  [[nodiscard]] std::size_t LineStart(std::size_t line) const;
  /// The code points in `[start, end)`, a CR LF counting one.
  [[nodiscard]] std::size_t CodePoints(std::size_t start,
                                       std::size_t end) const;

  /// A text's paragraphs are the text between its line breaks: `Breaks() + 1`
  /// of them, the last possibly empty. The first byte of paragraph `index`,
  /// which is `Size()` for an index past the last.
  [[nodiscard]] std::size_t ParagraphStart(std::size_t index) const;
  /// The end of paragraph `index`: its line break, or `Size()` for the last.
  [[nodiscard]] std::size_t ParagraphEnd(std::size_t index) const;
  /// The paragraph holding `byte`; a line break belongs to the paragraph it
  /// ends.
  [[nodiscard]] std::size_t ParagraphOf(std::size_t byte) const;

  /// Whether the two texts hold the same bytes, which it finds without
  /// reading the nodes the two share where they line up.
  [[nodiscard]] bool operator==(const TextRope &other) const;

 private:
  using Visitor = void (*)(void *, std::string_view);

  void Walk(std::size_t start, std::size_t end, Visitor visit,
            void *context) const;

  rope_detail::Ref root_;
};

}  // namespace solibre::display::scene

#endif  // SOLIBRE_DISPLAY_SCENE_TEXT_ROPE_H_
