// What the toolkit's Typing steps and the app framework's Reload step need of
// an undo stack (app-framework R5, toolkit-parts R44, R46, R47, R51,
// file-tracking R15): stand-in steps, keyed steps of their own that their
// owner drops, or puts back across the stack, by key; the clean mark's two
// rules for text the stack has no step for; and word of each step an app
// registers. An app that links only the undo library can ignore it.
#ifndef SOLIBRE_UNDO_STAND_INS_H_
#define SOLIBRE_UNDO_STAND_INS_H_

// jscpd:ignore-start (each header names the headers it uses, as the include
// check asks)
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <string_view>
#include <type_traits>
#include <utility>

#include <solibre/memory/memory.h>
#include <solibre/undo/error.h>
#include <solibre/undo/export.h>
#include <solibre/undo/undo_stack.h>
// jscpd:ignore-end

namespace solibre::undo {

/// The key by which a stand-in's owner finds it again: `owner` names what the
/// step belongs to (0 for none, which is never matched), `detail` which of
/// its steps.
struct StepKey {
  std::uint64_t owner = 0;   ///< What the step belongs to.
  std::uint64_t detail = 0;  ///< Which of the owner's steps.
};

/// The owner of the app framework's steps (its Reload step).
inline constexpr std::uint64_t kAppFrameworkOwner = 1;
/// The first owner free for an app's own stand-in steps.
inline constexpr std::uint64_t kFirstAppOwner = 2;
/// The last owner free for an app's own stand-in steps: the owners below
/// 2^32.
inline constexpr std::uint64_t kLastAppOwner = 0xFFFFFFFFU;
/// The first owner of the toolkit's steps, which it keys by window and node:
/// every owner from here up is the toolkit's.
inline constexpr std::uint64_t kFirstToolkitOwner = 0x100000000ULL;

/// The stand-in steps of one stack: keyed steps of their own, never grouped
/// with others, that their owner can drop, or put back across the stack, by
/// key. The toolkit's Typing steps and the app framework's Reload step are
/// stand-ins. The stack makes its one (`UndoStack::StandIns`) and no other can
/// be made, copied or moved.
class SOLIBRE_UNDO_EXPORT StandIns final {
 public:
  StandIns(const StandIns &) = delete;
  StandIns &operator=(const StandIns &) = delete;
  StandIns(StandIns &&) = delete;
  StandIns &operator=(StandIns &&) = delete;
  ~StandIns() = default;

  /// Registers a reversal, as `UndoStack::Register` takes one, as a step of its
  /// own named `name`, with `key`: outside Undo and Redo never grouped, not
  /// paused, and placed above an open group's step when the group closes;
  /// while a reversal runs, the step that reverses it, in the room the stack
  /// holds for it. The same errors as `UndoStack::Register`.
  template <typename F>
    requires std::is_invocable_r_v<UndoResult, std::decay_t<F> &>
  [[nodiscard]] std::expected<void, Error> Register(std::string_view name,
                                                    F &&reversal, StepKey key) {
    return detail::HoldReversal(
        std::forward<F>(reversal),
        [this, name, key](std::size_t bytes, const detail::ReversalOps *ops,
                          detail::ConstructReversal construct, void *source) {
          return RegisterErased(name, key, bytes, ops, construct, source);
        });
  }

  /// Drops each step whose key `match` accepts, a callable taking a
  /// `StepKey`, without running it; a key with owner 0 is never offered. The
  /// stack loses its clean mark when a step between its place and the mark
  /// goes.
  template <typename Match>
  void DropIf(const Match &match) {
    DropWhere(
        [](const void *context, const StepKey &key) {
          return (*static_cast<const Match *>(context))(key);
        },
        &match);
  }

  /// Puts the step `key` names back across the stack, unrun, when it is the
  /// latest step undone (the next to redo) or redone (the next to undo): it
  /// goes to the other side, and the clean mark stays where it was. False,
  /// with nothing changed, for any other step, for a step already put back,
  /// and while a reversal runs.
  [[nodiscard]] bool Restore(StepKey key);

  /// A change the stack was not told of, as text merged into a step: the stack
  /// is no longer clean if it is at its mark.
  void MarkDirty();
  /// A change the stack holds no step for: it is never clean again until the
  /// next `SetClean`.
  void LoseClean();

  /// Sets what runs after each step `UndoStack::Register` adds outside Undo
  /// and Redo, and after each `RemoveAll` and `SetClean` that succeeds: where
  /// a run of typing must end.
  void OnBreak(std::function<void()> handler);

  /// The memory the stack's steps are in: a port over the one the stack was
  /// given, which counts what is allocated through it toward the stack's
  /// `HeldBytes` and byte limit. It goes with the stack: whatever is
  /// allocated through it is freed before the stack is destroyed.
  [[nodiscard]] memory::MemoryPort &Memory() const;

  /// Whether `bytes` more allocated through `Memory` would keep the stack's
  /// held bytes within its byte limit (`UndoStack::SetByteLimit`); always,
  /// when none is set. For a step that grows, as typing does, to end where
  /// it would pass the limit, since the stack drops only older steps.
  [[nodiscard]] bool Fits(std::size_t bytes) const;

  /// Drops every keyed step, unrun, and the `OnBreak` handler, as the stack's
  /// destruction does: for an owner whose reversals name something that goes
  /// before the stack does.
  void Reset();

 private:
  friend class UndoStack;
  friend struct UndoStack::Impl;

  explicit StandIns(UndoStack &stack) : stack_(&stack) {}

  [[nodiscard]] std::expected<void, Error> RegisterErased(
      std::string_view name, StepKey key, std::size_t bytes,
      const detail::ReversalOps *ops, detail::ConstructReversal construct,
      void *source);
  void DropWhere(bool (*match)(const void *, const StepKey &),
                 const void *context);

  [[maybe_unused]] UndoStack *stack_;
};

}  // namespace solibre::undo

#endif  // SOLIBRE_UNDO_STAND_INS_H_
