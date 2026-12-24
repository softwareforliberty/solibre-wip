// An undo stack, modeled on AppKit's `NSUndoManager` (toolkit-parts R43 to
// R50, ADR 0025): the app registers how to reverse each change, and Undo and
// Redo run those reversals.
#ifndef SOLIBRE_TOOLKIT_UNDO_STACK_H_
#define SOLIBRE_TOOLKIT_UNDO_STACK_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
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
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/menu.h>
// jscpd:ignore-end

namespace solibre::toolkit {

namespace detail {
class CoreAccess;
}  // namespace detail

/// What a reversal reports (R48): that it changed something, or that it
/// changed nothing, which drops its step.
enum class UndoResult : std::uint8_t { kChanged, kNothing };

namespace detail {

/// How a registered reversal is run and destroyed, kept at the start of what
/// the stack holds of it. Not for callers.
struct ReversalOps {
  UndoResult (*invoke)(void *held);
  void (*destroy)(void *held);
};

/// Builds a held reversal in place from the callable at `source`.
using ConstructReversal = void (*)(void *where, const ReversalOps *ops,
                                   void *source);

/// What the stack holds of a reversal: its ops, then the callable itself.
template <typename Fn>
struct HeldReversal {
  const ReversalOps *ops;
  Fn fn;
};

}  // namespace detail

/// A stack of undo steps. Everything of it is called on the thread of the
/// event loop. The toolkit gives each window a stack on first use
/// (`Window::UndoStack`), and the app one (`Application::UndoStack`); a
/// `Document` has its own.
///
/// A reversal takes no memory of its own but the room the stack holds for
/// the one reversal it may register while it runs (R49): a change whose
/// reversal needs memory holds it from when it is registered.
class SOLIBRE_TOOLKIT_EXPORT UndoStack final {
 public:
  /// A stack of `application`, which outlives it, taking its memory from
  /// `memory`, which outlives it too.
  explicit UndoStack(Application &application,
                     memory::MemoryPort &memory = memory::HeapMemory());
  UndoStack(const UndoStack &) = delete;
  UndoStack &operator=(const UndoStack &) = delete;
  UndoStack(UndoStack &&) = delete;
  UndoStack &operator=(UndoStack &&) = delete;
  /// Destroys every step without running any reversal.
  ~UndoStack();

  /// Registers how to reverse a change, a callable giving an `UndoResult`,
  /// as a step named `name`: 1 to 59 bytes of display text, else
  /// `Error::kOutOfRange`, and nothing is registered. `merge_id`, when not 0,
  /// merges the step into the top undo step that has the same (R46).
  /// `Error::kNoMemory` says the stack could not hold it, and it is to be
  /// said before the app changes anything. While Undo or Redo runs, a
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

  /// Sets what runs, once at the end of each turn of the event loop in which
  /// whether the stack can undo or redo, either name or whether it is clean
  /// changed (R47).
  void OnChanged(std::function<void()> handler);

  /// Sets what runs when a ready-made item (`AddMenuItems`) asks this stack
  /// to undo or redo, given whether it is a redo: its own `Undo` or `Redo`,
  /// the error dropped, until set. A document sets it to its own virtual
  /// `Undo` and `Redo`, which an app may override.
  void OnAsked(std::function<void(bool redo)> handler);

  /// Adds an `Undo` and a `Redo` item to `menu`, which act on the active
  /// stack: that of the window that last had keyboard focus among those with
  /// one, else the application's (R50). They read `Undo <name>` and
  /// `Redo <name>`, and are disabled with no step or no stack. Shortcuts
  /// Super+Z and Super+Shift+Z. An error an item's Undo or Redo gives is
  /// dropped, the step staying. The menu's rules apply to the items.
  [[nodiscard]] static std::expected<void, Error> AddMenuItems(
      Application &application, Menu &menu);

 private:
  friend class detail::CoreAccess;

  struct Impl;

  template <typename F>
  [[nodiscard]] std::expected<void, Error> RegisterNamed(std::string_view name,
                                                         F &&reversal,
                                                         std::uint64_t merge_id,
                                                         bool named) {
    if constexpr (std::is_function_v<std::remove_reference_t<F>>) {
      // A function is held by its address.
      auto *const pointer = &reversal;
      return RegisterNamed(name, pointer, merge_id, named);
    } else {
      return RegisterHeld(name, std::forward<F>(reversal), merge_id, named);
    }
  }

  // The callable is moved from its address, in `construct`, once.
  // NOLINTBEGIN(cppcoreguidelines-missing-std-forward)
  template <typename F>
  [[nodiscard]] std::expected<void, Error> RegisterHeld(std::string_view name,
                                                        F &&reversal,
                                                        std::uint64_t merge_id,
                                                        bool named) {
    using Fn = std::decay_t<F>;
    using Held = detail::HeldReversal<Fn>;
    static_assert(alignof(Held) <= alignof(std::max_align_t));
    static constexpr detail::ReversalOps kOps{
        [](void *held) { return static_cast<Held *>(held)->fn(); },
        [](void *held) { static_cast<Held *>(held)->~Held(); }};
    return RegisterErased(
        name, named, merge_id, sizeof(Held), &kOps,
        [](void *where, const detail::ReversalOps *ops, void *source) {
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
  // NOLINTEND(cppcoreguidelines-missing-std-forward)

  [[nodiscard]] std::expected<void, Error> RegisterErased(
      std::string_view name, bool named, std::uint64_t merge_id,
      std::size_t bytes, const detail::ReversalOps *ops,
      detail::ConstructReversal construct, void *source);

  std::unique_ptr<Impl> impl_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_UNDO_STACK_H_
