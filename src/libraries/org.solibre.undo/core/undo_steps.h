// The steps of an undo stack (toolkit-parts R43 to R49, ADRs 0025 and 0034;
// app-framework R2): how to
// reverse each change, grouped, merged, limited and marked clean, all in
// memory taken through a memory port, so that registering a step either says
// `kNoMemory` before the app changes anything or holds the step and joins it
// to the stack without failing. Undo and Redo reserve what the step they run
// will register, so they never run out of memory half way. Steps and
// reversals are intrusive lists in port memory: no `std::` container is on
// the registration path. Pure.
#ifndef SOLIBRE_UNDO_CORE_UNDO_STEPS_H_
#define SOLIBRE_UNDO_CORE_UNDO_STEPS_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <new>
#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>

#include <solibre/memory/memory.h>
#include <solibre/undo/error.h>

namespace solibre::undo::detail {

/// What a reversal reports (R48): it changed something, or nothing.
enum class UndoOutcome : std::uint8_t { kChanged, kNothing };

/// What `Undo` and `Redo` did.
enum class UndoRan : std::uint8_t { kChanged, kNothing };

/// The most bytes of a step's name (R50).
inline constexpr std::size_t kMostUndoNameBytes = 59;

/// Whether `name` may name a step: one to `kMostUndoNameBytes` bytes of
/// display text (R50).
[[nodiscard]] bool IsUndoName(std::string_view name);

// The nodes are plain data the stack links; callers never touch them.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// The key by which a step's owner finds it again: `owner` names what the
/// step belongs to (0 for none), `detail` which of its steps.
struct StepKey {
  std::uint64_t owner = 0;
  std::uint64_t detail = 0;
  bool operator==(const StepKey &) const = default;
};

/// One registered reversal in memory from the port. Not for callers.
struct ReversalNode {
  ReversalNode *next = nullptr;
  UndoOutcome (*invoke)(ReversalNode *) = nullptr;
  void (*destroy)(ReversalNode *) = nullptr;
  std::size_t bytes = 0;
};

/// One step: its reversals, newest first. Not for callers.
struct StepNode {
  StepNode *older = nullptr;
  StepNode *newer = nullptr;
  ReversalNode *reversals = nullptr;
  std::uint64_t id = 0;
  std::uint64_t merge_id = 0;
  StepKey key;
  bool redone = false;
  /// Put back across the stack by `Restore`, which does so once.
  bool restored = false;
  std::uint8_t name_size = 0;
  std::array<char, kMostUndoNameBytes> name{};
  [[nodiscard]] std::string_view Name() const {
    return {name.data(), name_size};
  }
};

/// A list of steps, oldest first.
struct StepList {
  StepNode *oldest = nullptr;
  StepNode *newest = nullptr;
  std::size_t count = 0;
};

/// What a registration may say beyond its name: a merge id (0 for none,
/// R46), the key by which its owner finds the step again, and whether it is
/// a Typing step (R44), which is a step of its own.
struct StepOptions {
  std::uint64_t merge_id = 0;
  StepKey key = {};
  bool standalone = false;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// A memory port that counts the bytes allocated through it and not yet
/// freed, over the port it is given, which outlives it (R47).
class CountingPort final : public memory::MemoryPort {
 public:
  explicit CountingPort(memory::MemoryPort &memory) : memory_(&memory) {}
  [[nodiscard]] std::optional<void *> Allocate(std::size_t bytes) override {
    const std::optional<void *> block = memory_->Allocate(bytes);
    if (block.has_value()) {
      held_ += bytes;
    }
    return block;
  }
  void Free(void *memory, std::size_t bytes) override {
    memory_->Free(memory, bytes);
    held_ -= bytes;
  }
  /// The bytes allocated through the port and not yet freed.
  [[nodiscard]] std::size_t Held() const { return held_; }

 private:
  memory::MemoryPort *memory_;
  std::size_t held_ = 0;
};

class UndoSteps {
 public:
  explicit UndoSteps(memory::MemoryPort &memory) : memory_(memory) {}
  UndoSteps(const UndoSteps &) = delete;
  UndoSteps &operator=(const UndoSteps &) = delete;
  UndoSteps(UndoSteps &&) = delete;
  UndoSteps &operator=(UndoSteps &&) = delete;
  /// Destroys every step without running any reversal.
  ~UndoSteps();

  /// Registers how to reverse a change (R43): `reversal` is a callable giving
  /// an `UndoOutcome`. `kNoMemory` leaves the stack as it was; `kOutOfRange`
  /// for a name over 59 bytes. While paused nothing is kept and it succeeds,
  /// but for a standalone (Typing) step, which pausing doesn't apply to.
  // The reversal is forwarded from its address, in `Construct`, once.
  // NOLINTBEGIN(cppcoreguidelines-missing-std-forward)
  template <typename F>
  [[nodiscard]] std::expected<void, Error> Register(std::string_view name,
                                                    F &&reversal,
                                                    StepOptions options = {}) {
    using Fn = std::decay_t<F>;
    static_assert(alignof(Fn) <= alignof(std::max_align_t));
    return RegisterErased(
        name, sizeof(Fn),
        Ops{[](ReversalNode *n) { return (*static_cast<Fn *>(Held(n)))(); },
            [](ReversalNode *n) { static_cast<Fn *>(Held(n))->~Fn(); }},
        [](void *where, void *source) {
          ::new (where) Fn(std::forward<F>(
              *static_cast<std::remove_reference_t<F> *>(source)));
        },
        &reversal, options);
  }
  // NOLINTEND(cppcoreguidelines-missing-std-forward)

  /// How a reversal held in a block runs and is destroyed.
  struct Ops {
    UndoOutcome (*invoke)(ReversalNode *);
    void (*destroy)(ReversalNode *);
  };
  /// Builds the reversal in the room it is given, from `source`.
  using Construct = void (*)(void *where, void *source);

  /// `Register` for a reversal erased by the caller: `bytes` of room are held
  /// before `construct` builds it, which can't fail, so a registration still
  /// says `kNoMemory` before anything is built.
  [[nodiscard]] std::expected<void, Error> RegisterErased(
      std::string_view name, std::size_t bytes, const Ops &ops,
      Construct construct, void *source, StepOptions options = {});

  /// The room of a reversal's block that holds what `construct` built.
  [[nodiscard]] static void *Held(ReversalNode *node) {
    // The callable lives in the block, just past the node's header.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast,cppcoreguidelines-pro-bounds-pointer-arithmetic)
    return reinterpret_cast<unsigned char *>(node) + kHeader;
  }

  std::expected<void, Error> BeginGroup();
  std::expected<void, Error> EndGroup();
  void Pause() { ++paused_; }
  std::expected<void, Error> Resume();

  /// The turn ends: open groups close and what was registered joins the
  /// stack as one step. Never fails.
  void EndTurn();

  /// R45: 0 for none, else 1 to 1,000.
  std::expected<void, Error> SetLimit(std::size_t limit);

  /// R47: keeps the bytes held through `Memory` at most `bytes` (0 for no
  /// limit) as far as dropping undo steps can, as `SetLimit` does for their
  /// count.
  void SetByteLimit(std::size_t bytes);
  /// Whether `bytes` more held through `Memory` would stay within the byte
  /// limit; always, with none set.
  [[nodiscard]] bool Fits(std::size_t bytes) const {
    return byte_limit_ == 0 || memory_.Held() + bytes <= byte_limit_;
  }

  /// Destroys every step, undo, redo and waiting, running none, and loses the
  /// clean mark; `kOutOfRange` while a group is open or a reversal runs.
  [[nodiscard]] std::expected<void, Error> RemoveAll();

  /// R43, R44, R48: runs the top step, `kOutOfRange` while a group is open or
  /// a reversal runs, `kNoMemory` with nothing changed when the room for
  /// what it registers can't be had.
  std::expected<UndoRan, Error> Undo() { return Run(false); }
  std::expected<UndoRan, Error> Redo() { return Run(true); }

  /// R47: marks the place the stack is at.
  std::expected<void, Error> SetClean();
  [[nodiscard]] bool IsClean() const;
  /// A change the stack was not told of, as text merged into a step: the
  /// stack is no longer clean if it is at its mark.
  void MarkDirty();
  /// A change the stack holds no step for: it is never clean again until the
  /// next `SetClean` (R47).
  void LoseClean() { clean_valid_ = false; }

  /// Drops each step whose key `match` accepts (a key with owner 0 is
  /// never offered), without running it, as a stale answer or a field's
  /// removal does (R48, R51). The stack loses its clean mark when a step
  /// between its place and the mark goes (R47).
  // jscpd:ignore-start (the public stand-ins' adapter, over a key of its own)
  template <typename Match>
  void DropIf(const Match &match) {
    DropWhere(
        [](const void *context, const StepKey &key) {
          return (*static_cast<const Match *>(context))(key);
        },
        &match);
  }
  // jscpd:ignore-end

  /// Puts the step `key` names back across the stack, unrun, when it is the
  /// latest step undone (top of the redo steps) or redone (top of the undo
  /// steps) and was not put back already; the clean mark stays where it was.
  /// False, changing nothing, otherwise and while a reversal runs.
  bool Restore(const StepKey &key);

  [[nodiscard]] bool CanUndo() const { return undo_.count > 0; }
  [[nodiscard]] bool CanRedo() const { return redo_.count > 0; }
  [[nodiscard]] std::string_view UndoName() const {
    return undo_.newest == nullptr ? std::string_view{} : undo_.newest->Name();
  }
  [[nodiscard]] std::string_view RedoName() const {
    return redo_.newest == nullptr ? std::string_view{} : redo_.newest->Name();
  }
  /// Whether a reversal is running.
  [[nodiscard]] bool Running() const { return running_; }
  /// The memory the stack's steps are in, which counts what is allocated
  /// through it.
  [[nodiscard]] memory::MemoryPort &Memory() { return memory_; }
  /// The bytes allocated through `Memory` and not yet freed (R47).
  [[nodiscard]] std::size_t HeldBytes() const { return memory_.Held(); }

  /// R47: whether can-undo, can-redo, a title or clean changed since the last
  /// call (the first call reports a change).
  [[nodiscard]] bool TakeChanged();

 private:
  static constexpr std::size_t kHeader =
      (sizeof(ReversalNode) + alignof(std::max_align_t) - 1) /
      alignof(std::max_align_t) * alignof(std::max_align_t);

  ReversalNode *TakeBlock(std::size_t bytes);
  void FreeBlock(ReversalNode *node);
  void FreeReversals(ReversalNode *head);
  void FreePool();
  bool Reserve();
  StepNode *NewStep();
  ReversalNode *TakeSlot(std::size_t bytes);
  void Add(ReversalNode *node, std::string_view name,
           const StepOptions &options);
  void AddStandalone(ReversalNode *node, StepNode *own, std::string_view name,
                     const StepOptions &options);
  void Join(StepList &into, std::uint64_t id, bool redone);
  [[nodiscard]] bool MergesIntoTop(const StepList &into) const;
  /// The room a registration needs, held before anything is built in it.
  struct Claimed {
    ReversalNode *node = nullptr;
    StepNode *own = nullptr;
  };
  [[nodiscard]] std::expected<Claimed, Error> Claim(std::size_t bytes,
                                                    bool standalone);
  [[nodiscard]] bool HoldBlocksFor(const StepNode &step);
  bool RunReversals(StepNode &step);
  void Place(StepNode *step);
  void CloseTurn();
  static void Push(StepList &list, StepNode *step);
  static void Unlink(StepList &list, StepNode *step);
  void Destroy(StepNode *step);
  void DropAll(StepList &list);
  void DropOldest();
  void DropWhere(bool (*match)(const void *, const StepKey &),
                 const void *context);
  [[nodiscard]] bool OverLimit() const;
  /// Drops the oldest undo steps while a limit is passed, when a step is
  /// placed or a merge grows one and when a limit is set; never at an Undo,
  /// a Redo or an allocation.
  void EnforceLimit();
  [[nodiscard]] static bool CanRestore(const StepNode *step, const StepKey &key,
                                       bool redone);
  std::expected<UndoRan, Error> Run(bool redo);
  [[nodiscard]] std::uint64_t Position() const {
    return undo_.newest == nullptr ? 0 : undo_.newest->id;
  }
  void LoseCleanIf(std::uint64_t id);
  void LoseCleanIfBetween(std::uint64_t id);

  CountingPort memory_;
  /// The room held for the step the pending registrations will become.
  StepNode *spare_ = nullptr;
  /// Blocks held for what a running reversal registers.
  ReversalNode *pool_ = nullptr;
  /// The block held for the reversal now running; none once it is used.
  ReversalNode *slot_ = nullptr;
  std::size_t limit_ = 0;
  std::size_t byte_limit_ = 0;
  std::size_t paused_ = 0;
  std::size_t depth_ = 0;
  std::uint64_t next_id_ = 1;
  std::uint64_t clean_id_ = 0;
  StepList undo_;
  StepList redo_;
  /// Typing steps that came while an explicit group was open, to go above
  /// its step when it closes.
  StepList waiting_;
  /// What is being registered, newest first.
  StepNode pending_;
  bool pending_open_ = false;
  bool slot_open_ = false;
  bool running_ = false;
  bool clean_valid_ = true;
  /// The state `TakeChanged` last saw.
  struct Seen {
    bool known = false;
    bool can_undo = false;
    bool can_redo = false;
    bool clean = false;
    std::array<char, kMostUndoNameBytes> undo{};
    std::array<char, kMostUndoNameBytes> redo{};
    std::uint8_t undo_size = 0;
    std::uint8_t redo_size = 0;
  };
  Seen seen_;
};

}  // namespace solibre::undo::detail

#endif  // SOLIBRE_UNDO_CORE_UNDO_STEPS_H_
