// A window's model and what the window's object has set to hear of it: what
// the worker tells it of its size and of its close button (toolkit-demo R51,
// R57). The application owns the window's object, which owns this.
#ifndef SOLIBRE_TOOLKIT_API_WINDOW_NODE_H_
#define SOLIBRE_TOOLKIT_API_WINDOW_NODE_H_

#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
#include <solibre/undo/undo_stack.h>

#include "core/events.h"
#include "core/toolkit_core.h"
#include "core/window_model.h"
#include "undo_registry.h"

namespace solibre::toolkit::detail {

class WindowNode final : public WindowEvents {
 public:
  /// The keysym of Escape.
  static constexpr std::uint32_t kEscapeKeysym = 0xff1b;

  /// A window of the `id` in the loop of `core`, which it registers.
  WindowNode(ToolkitCore &core, std::uint32_t id, WindowSpec spec)
      : core_(&core), model_(id, std::move(spec), this, core.Changes()) {
    core.Register(model_);
  }
  /// Takes the content out of the window and the window out of the loop.
  ~WindowNode() override {
    NotifyClosing();
    // A stack the window made for itself after it closed.
    ReleaseStack();
    content_.reset();
    core_->Unregister(model_.Id());
  }

  WindowNode(const WindowNode &) = delete;
  WindowNode &operator=(const WindowNode &) = delete;
  WindowNode(WindowNode &&) = delete;
  WindowNode &operator=(WindowNode &&) = delete;

  /// The window's model.
  [[nodiscard]] WindowModel &Model() { return model_; }
  /// The window's content, which it owns.
  [[nodiscard]] std::unique_ptr<Widget> &Content() { return content_; }

  /// The stack the window made for itself, made on first use, and the one it
  /// uses now.
  [[nodiscard]] std::unique_ptr<undo::UndoStack> &OwnStack() {
    return own_stack_;
  }
  /// The stack the window uses, none once it has let go of it, as it does
  /// when it closes (a document's stack goes after its window's use of it).
  [[nodiscard]] undo::UndoStack *Stack() const { return stack_; }
  /// Has the window use `stack`, which `registry` linked for it, and which
  /// outlives that use.
  void SetStack(undo::UndoStack &stack, UndoRegistry &registry) {
    stack_ = &stack;
    registry_ = &registry;
  }
  /// The window lets go of its stack: its fields' Typing steps go, and the
  /// stack's link with the window's use of it.
  void ReleaseStack() {
    if (stack_ == nullptr) {
      return;
    }
    if (StackEvents *events = Events()) {
      events->ForgetWindow(model_.Id());
    }
    core_->Stacks().SetStack(model_.Id(), nullptr);
    registry_->Release(*stack_);
    stack_ = nullptr;
    registry_ = nullptr;
  }
  /// What tells the stack the window uses, none once it has gone.
  [[nodiscard]] StackEvents *Events() const {
    return core_->Stacks().StackAs<StackEvents>(model_.Id());
  }
  /// A field or text area left the window: its Typing steps go (R51).
  void FieldLeft(std::uint32_t node) override {
    const FieldKey field{.window = model_.Id(), .node = node};
    if (StackEvents *events = Events()) {
      events->Forget(field);
    }
    core_->Texts().Left(field);
  }
  /// A box that takes presses left the window: its press is lost (R9).
  void BoxLeft(std::uint32_t node) override {
    core_->BoxLeft(model_.Id(), node);
  }
  /// A field stays and drops its steps, as on losing the focus.
  void ForgetTyping(std::uint32_t node) override {
    core_->Texts().Focus({.window = model_.Id(), .node = node}, false);
  }

  /// The loop the window is in.
  [[nodiscard]] ToolkitCore &Core() { return *core_; }

  /// What takes the window's requests to the desktop.
  [[nodiscard]] DesktopPort &Requests() { return core_->DesktopRequests(); }

  /// Asks the loop to close the window at the end of the turn, and tells the
  /// close watchers.
  void RequestClose() {
    NotifyClosing();
    core_->CloseWindow(model_.Id());
  }
  /// Sets what runs once, whichever way the window closes: by `Close`, by its
  /// close button, or at its destruction. It runs no more once `life`
  /// has expired. Dropped watchers whose `life` has expired go with it.
  void OnClosing(std::weak_ptr<void> life, std::function<void()> watcher) {
    std::erase_if(watchers_,
                  [](const Watcher &each) { return each.life.expired(); });
    watchers_.push_back({.life = std::move(life), .fn = std::move(watcher)});
  }
  /// Adds a watcher that runs once whichever way the window closes, for as
  /// long as the window lives (`Window::OnClosed`).
  void OnClosed(std::function<void()> handler) {
    OnClosing(std::weak_ptr<void>(life_), std::move(handler));
  }
  /// Gives the window an object to keep for as long as the window lives: the
  /// application then owns it as it owns the window.
  void Hold(std::shared_ptr<void> object) { held_ = std::move(object); }
  /// Sets what decides whether the close button closes the window.
  void OnClose(std::function<bool()> handler) {
    on_close_ = std::move(handler);
  }
  /// Sets what runs when the window is resized.
  void OnResized(std::function<void(Size)> handler) {
    on_resized_ = std::move(handler);
  }

  /// Runs the resize handler.
  void Resized(Size size) override {
    if (on_resized_) {
      const auto handler = on_resized_;
      handler(size);
    }
  }
  /// Sets what runs for each key the desktop does not take.
  void OnKey(std::function<void(const toolkit::Key &)> handler) {
    on_key_ = std::move(handler);
  }
  /// Sets what runs when the window gains or loses keyboard focus.
  void OnFocused(std::function<void(bool)> handler) {
    on_focused_ = std::move(handler);
  }

  /// A key goes to the nodes that take keys, such as a list with its keys on or
  /// a search field, if one of them takes it; else Escape pressed in a panel
  /// window closes it as its close button does (toolkit-parts R11); else the
  /// key handler runs.
  void Key(const toolkit::Key &key, std::int32_t focus) override {
    if (FocusTakes(key, focus) || ListTakes(key)) {
      return;
    }
    if (key.pressed && key.keysym == kEscapeKeysym &&
        model_.Kind() == WindowKind::kPanel) {
      if (Close()) {
        core_->CloseWindow(model_.Id());
      }
      return;
    }
    if (on_key_) {
      const auto handler = on_key_;
      handler(key);
    }
  }
  /// Runs the focus handler.
  void Focused(bool focused) override {
    if (on_focused_) {
      const auto handler = on_focused_;
      handler(focused);
    }
  }
  /// Asks the close handler, and closes when there is none.
  [[nodiscard]] bool Close() override {
    if (!on_close_) {
      return true;
    }
    const auto handler = on_close_;
    const bool closes = handler();
    if (closes) {
      NotifyClosing();
    }
    return closes;
  }

 private:
  // Whether the node the worker's focus is on, or the nearest node above it
  // that has a key taker by focus, took `key` (toolkit-showcase R4).
  [[nodiscard]] bool FocusTakes(const toolkit::Key &key, std::int32_t focus) {
    if (focus < 0) {
      return false;
    }
    const NodeState *node = model_.Find(static_cast<std::uint32_t>(focus));
    for (; node != nullptr; node = node->Parent()) {
      NodeEvents *events = node->Events();
      if (events != nullptr && events->FocusKeyPressed(key, core_->Now())) {
        return true;
      }
    }
    return false;
  }

  // Whether a node of the window that takes its keys took `key`: each such
  // node, in tree order, until one does.
  [[nodiscard]] bool ListTakes(const toolkit::Key &key) {
    return std::ranges::any_of(
        model_.Root().Subtree(), [this, &key](NodeState *node) {
          NodeEvents *events = node->Events();
          return events != nullptr && events->TakesKeys() &&
                 events->KeyPressed(key, core_->Now());
        });
  }

  // What hears of the window's close: once, then no more.
  struct Watcher {
    std::weak_ptr<void> life;
    std::function<void()> fn;
  };

  void NotifyClosing() {
    if (closing_notified_) {
      return;
    }
    closing_notified_ = true;
    // Before the watchers, one of which may end the document whose stack the
    // window uses.
    ReleaseStack();
    // A copy, as a watcher may add to the list or close other windows.
    const std::vector<Watcher> watchers = std::exchange(watchers_, {});
    for (const Watcher &each : watchers) {
      if (!each.life.expired()) {
        each.fn();
      }
    }
  }

  ToolkitCore *core_;
  std::function<bool()> on_close_;
  std::function<void(Size)> on_resized_;
  std::function<void(const toolkit::Key &)> on_key_;
  std::function<void(bool)> on_focused_;
  WindowModel model_;
  undo::UndoStack *stack_ = nullptr;
  UndoRegistry *registry_ = nullptr;
  // The window's own stack is destroyed after the window has let go of it
  // (`ReleaseStack`), which is when its link goes.
  std::unique_ptr<undo::UndoStack> own_stack_;
  // After the model, so that it is destroyed first, while its parent lives.
  std::unique_ptr<Widget> content_;
  std::vector<Watcher> watchers_;
  // Alive as long as the window: what the `OnClosed` watchers hang on.
  std::shared_ptr<int> life_ = std::make_shared<int>(0);
  bool closing_notified_ = false;
  // Last, so that what the window holds goes first.
  std::shared_ptr<void> held_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_API_WINDOW_NODE_H_
