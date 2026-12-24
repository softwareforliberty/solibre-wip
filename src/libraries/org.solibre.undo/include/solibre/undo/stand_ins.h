// What the toolkit's Typing steps need of an undo stack (app-framework R5,
// toolkit-parts R44, R46, R47, R51): keyed steps of their own, dropped by key,
// the clean mark's two rules for text the stack has no step for, and word of
// each step an app registers. An app that links only the undo library can
// ignore it.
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

/// The stand-ins of one stack, which exist for the toolkit's Typing steps:
/// steps of their own that a joined text field's worker history stands in the
/// stack. The stack makes its one (`UndoStack::StandIns`) and no other can be
/// made, copied or moved.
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

  /// The memory the stack's steps are in.
  [[nodiscard]] memory::MemoryPort &Memory() const;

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
