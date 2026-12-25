// An undo stack, modeled on AppKit's `NSUndoManager` (toolkit-parts R43 to
// R50, app-framework R2 to R4, ADRs 0025 and 0034): the app registers how to
// reverse each change, and Undo and Redo run those reversals. The stack knows
// no window and no event loop: its owner ends each turn.
#ifndef SOLIBRE_UNDO_UNDO_STACK_H_
#define SOLIBRE_UNDO_UNDO_STACK_H_

// jscpd:ignore-start (each header names the headers it uses, as the include
// check asks)
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <new>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <solibre/memory/memory.h>
#include <solibre/undo/error.h>
#include <solibre/undo/export.h>
// jscpd:ignore-end

namespace solibre::undo {

class StandIns;

/// What a reversal reports (toolkit-parts R48): that it changed something, or
/// that it changed nothing, which drops its step.
enum class UndoResult : std::uint8_t { kChanged, kNothing };

namespace detail {

/// How a registered reversal is run and destroyed, kept at the start of what
/// the stack holds of it. Not for callers.
struct ReversalOps {
  UndoResult (*invoke)(void *held);  ///< Runs the held reversal.
  void (*destroy)(void *held);       ///< Destroys the held reversal.
};

/// Builds a held reversal in place from the callable at `source`.
using ConstructReversal = void (*)(void *where, const ReversalOps *ops,
                                   void *source);

/// What the stack holds of a reversal: its ops, then the callable itself.
template <typename Fn>
struct HeldReversal {
  const ReversalOps *ops;  ///< How to run and destroy it.
  Fn fn;                   ///< The callable.
};

/// Hands the stack a reversal as an erased registration, which `erased` makes
/// with the room it needs, how to run and destroy it, how to build it and
/// where it is: `erased(bytes, ops, construct, source)`. The callable is
/// moved from its address, in `construct`, once. Not for callers.
// NOLINTBEGIN(cppcoreguidelines-missing-std-forward)
template <typename F, typename Erased>
[[nodiscard]] std::expected<void, Error> HoldReversal(F &&reversal,
                                                      Erased &&erased) {
  if constexpr (std::is_function_v<std::remove_reference_t<F>>) {
    // A function is held by its address.
    auto *const pointer = &reversal;
    return HoldReversal(pointer, std::forward<Erased>(erased));
  } else {
    using Fn = std::decay_t<F>;
    using Held = HeldReversal<Fn>;
    static_assert(alignof(Held) <= alignof(std::max_align_t));
    static constexpr ReversalOps kOps{
        [](void *held) { return static_cast<Held *>(held)->fn(); },
        [](void *held) { static_cast<Held *>(held)->~Held(); }};
    return erased(
        sizeof(Held), &kOps,
        [](void *where, const ReversalOps *ops, void *source) {
          ::new (where) Held{
              ops, Fn(std::forward<F>(
                       *static_cast<std::remove_reference_t<F> *>(source)))};
        },
        // The callable is read, or moved when it was given as an rvalue, once.
        // NOLINTBEGIN(cppcoreguidelines-pro-type-const-cast,bugprone-multi-level-implicit-pointer-conversion)
        const_cast<void *>(
            static_cast<const void *>(std::addressof(reversal))));
    // NOLINTEND(cppcoreguidelines-pro-type-const-cast,bugprone-multi-level-implicit-pointer-conversion)
  }
}
// NOLINTEND(cppcoreguidelines-missing-std-forward)

}  // namespace detail

/// A stack of undo steps. Everything of it is called on one thread. Its owner
/// calls `EndTurn` at the end of each turn of its loop; the toolkit does it
/// for each stack it makes or is given.
///
/// A reversal takes no memory of its own but the room the stack holds for
/// the one reversal it may register while it runs (toolkit-parts R49): a
/// change whose reversal needs memory holds it from when it is registered.
class SOLIBRE_UNDO_EXPORT UndoStack final {
 public:
  /// A stack taking its memory from `memory`, which outlives it.
  explicit UndoStack(memory::MemoryPort &memory = memory::HeapMemory());
  UndoStack(const UndoStack &) = delete;
  UndoStack &operator=(const UndoStack &) = delete;
  UndoStack(UndoStack &&) = delete;
  UndoStack &operator=(UndoStack &&) = delete;
  /// Destroys every step without running any reversal.
  ~UndoStack();

  /// Registers how to reverse a change, a callable giving an `UndoResult`,
  /// as a step named `name`: 1 to 59 bytes of display text, else
  /// `Error::kOutOfRange`, and nothing is registered. `merge_id`, when not 0,
  /// merges the step into the top undo step that has the same (toolkit-parts
  /// R46). `Error::kNoMemory` says the stack could not hold it, and it is to
  /// be said before the app changes anything. While Undo or Redo runs, a
  /// reversal registers the step that reverses it (R43). Ignored while
  /// paused.
  template <typename F>
    requires std::is_invocable_r_v<UndoResult, std::decay_t<F> &>
  [[nodiscard]] std::expected<void, Error> Register(
      std::string_view name, F &&reversal, std::uint64_t merge_id = 0) {
    return RegisterNamed(name, std::forward<F>(reversal), merge_id, true);
  }

  /// `Register` for a step that has no name, which its menu items show as
  /// `Undo` and `Redo` alone.
  template <typename F>
    requires std::is_invocable_r_v<UndoResult, std::decay_t<F> &>
  [[nodiscard]] std::expected<void, Error> Register(
      F &&reversal, std::uint64_t merge_id = 0) {
    return RegisterNamed({}, std::forward<F>(reversal), merge_id, false);
  }

  /// Opens a group: what is registered until the matching `EndGroup` is one
  /// step, named as the first registration named it. Groups nest (R44).
  /// `Error::kNoMemory` when its room can't be held, changing nothing.
  [[nodiscard]] std::expected<void, Error> BeginGroup();
  /// Closes the innermost group; `Error::kOutOfRange` with none open.
  [[nodiscard]] std::expected<void, Error> EndGroup();
  /// Pauses registration: what is registered until the matching `Resume` is
  /// not kept. Pauses nest.
  void Pause();
  /// Ends one `Pause`; `Error::kOutOfRange` with none.
  [[nodiscard]] std::expected<void, Error> Resume();
  /// Keeps at most `limit` steps, 1 to 1,000 (0 for no limit), dropping the
  /// oldest; `Error::kOutOfRange` for any other (R45).
  [[nodiscard]] std::expected<void, Error> SetLimit(std::size_t limit);
  /// Keeps at most `bytes` of memory held through the stack's memory (0 for
  /// no limit), dropping the oldest undo steps as `SetLimit` does: only as
  /// many as needed, when a step is placed or grows by a merge and at this
  /// call, never the newest step, a redo step, or at an Undo, a Redo or an
  /// allocation (R47). Redo steps and what is held for a step to come count.
  void SetByteLimit(std::size_t bytes);
  /// The bytes held through the stack's memory: its undo and redo steps, its
  /// own room for the next step, and what a component allocated through
  /// `StandIns().Memory()` and still holds.
  [[nodiscard]] std::size_t HeldBytes() const;

  /// Runs the top undo step's reversals, newest first, and what they
  /// register becomes the redo step. `Error::kNoMemory` when the room for
  /// what the step registers can't be held, before any reversal runs, and
  /// `Error::kOutOfRange` while a group is open or a reversal runs (R44),
  /// each changing nothing. With no step it does nothing.
  [[nodiscard]] std::expected<void, Error> Undo();
  /// The same for the top redo step.
  [[nodiscard]] std::expected<void, Error> Redo();

  /// Destroys every step, undo and redo, running no reversal, as
  /// NSUndoManager's `removeAllActions` does, for an app that replaces what the
  /// steps change; the clean mark is lost. The same errors as `Undo` for a
  /// group open or a reversal running.
  [[nodiscard]] std::expected<void, Error> RemoveAll();

  /// Marks the place the stack is at, as a save does (R47); the same errors
  /// as `Undo` for a group open or a reversal running.
  [[nodiscard]] std::expected<void, Error> SetClean();
  /// Whether the stack is at its clean mark.
  [[nodiscard]] bool IsClean() const;

  /// Whether there is a step to undo.
  [[nodiscard]] bool CanUndo() const;
  /// Whether there is a step to redo.
  [[nodiscard]] bool CanRedo() const;
  /// The name of the step Undo or Redo would run: empty for an unnamed one or
  /// none.
  [[nodiscard]] std::string UndoName() const;
  /// The name of the step Redo would run, as `UndoName`.
  [[nodiscard]] std::string RedoName() const;

  /// The turn of the owner's loop ends (R4): the groups still open close, what
  /// was registered since the last call joins the stack as one step, and
  /// `OnChanged` runs once if whether the stack can undo or redo, either name
  /// or whether it is clean changed since the last call (R47).
  void EndTurn();

  /// Sets what runs, once at the end of each turn (`EndTurn`) in which
  /// whether the stack can undo or redo, either name or whether it is clean
  /// changed.
  void OnChanged(std::function<void()> handler);

  /// Sets what runs when a ready-made item (the toolkit's `AddUndoItems`) asks
  /// this stack to undo or redo, given whether it is a redo: its own `Undo` or
  /// `Redo`, the error dropped, until set. A document sets it to its own
  /// virtual `Undo` and `Redo`, which an app may override.
  void OnAsked(std::function<void(bool redo)> handler);

  /// What a ready-made Undo item asks: the handler `OnAsked` set, else `Undo`
  /// with the error dropped, the step staying.
  void AskUndo();
  /// What a ready-made Redo item asks, as `AskUndo`.
  void AskRedo();

  /// The stack's one set of stand-ins, which the toolkit's Typing steps use
  /// (R5). An app may ignore it.
  [[nodiscard]] class StandIns &StandIns();

 private:
  friend class solibre::undo::StandIns;

  struct Impl;

  template <typename F>
  [[nodiscard]] std::expected<void, Error> RegisterNamed(std::string_view name,
                                                         F &&reversal,
                                                         std::uint64_t merge_id,
                                                         bool named) {
    return detail::HoldReversal(
        std::forward<F>(reversal),
        [this, name, merge_id, named](
            std::size_t bytes, const detail::ReversalOps *ops,
            detail::ConstructReversal construct, void *source) {
          return RegisterErased(name, named, merge_id, bytes, ops, construct,
                                source);
        });
  }

  [[nodiscard]] std::expected<void, Error> RegisterErased(
      std::string_view name, bool named, std::uint64_t merge_id,
      std::size_t bytes, const detail::ReversalOps *ops,
      detail::ConstructReversal construct, void *source);

  std::unique_ptr<Impl> impl_;
};

}  // namespace solibre::undo

#endif  // SOLIBRE_UNDO_UNDO_STACK_H_
