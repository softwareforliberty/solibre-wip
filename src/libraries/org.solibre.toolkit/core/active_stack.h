// Which undo stack Undo and Redo act on (toolkit-parts R50): the stack of the
// window that last had keyboard focus among those with one, else the app's
// own, else none, as `QUndoGroup` forwards to one active stack. It names the
// stacks only by address and never reaches them. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_ACTIVE_STACK_H_
#define SOLIBRE_TOOLKIT_CORE_ACTIVE_STACK_H_

#include <cstdint>
#include <map>

namespace solibre::toolkit::detail {

class ActiveStack {
 public:
  /// The window `window` has the stack `stack`, which may be the stack of
  /// another window too, or none.
  void SetStack(std::uint32_t window, const void *stack);
  /// The window gained keyboard focus.
  void Focus(std::uint32_t window);
  /// The window is gone.
  void Remove(std::uint32_t window);
  /// The window's stack, or null.
  [[nodiscard]] const void *Stack(std::uint32_t window) const;
  /// The stack is going: no window has it any more.
  void Detach(const void *stack);
  /// The stack Undo and Redo act on: that of the window with a stack that
  /// last had focus, else `app_stack`, which may be null.
  [[nodiscard]] const void *Pick(const void *app_stack) const;

  /// `Stack`, as the type the caller set it as.
  template <typename S>
  [[nodiscard]] S *StackAs(std::uint32_t window) const {
    // The caller set the pointer from a `Stack *`, which this gives back.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast,bugprone-casting-through-void)
    return static_cast<S *>(const_cast<void *>(Stack(window)));
  }
  /// `Pick`, as the type the caller set its stacks as.
  template <typename S>
  [[nodiscard]] S *PickAs(S *app_stack) const {
    // As `StackAs`.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast,bugprone-casting-through-void)
    return static_cast<S *>(const_cast<void *>(Pick(app_stack)));
  }

 private:
  struct Window {
    const void *stack = nullptr;
    // When the window last gained focus: 0 before it ever did.
    std::uint64_t focused = 0;
  };

  std::map<std::uint32_t, Window> windows_;
  std::uint64_t clock_ = 0;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_ACTIVE_STACK_H_
