// A window's model and what the window's object has set to hear of it: what
// the worker tells it of its size and of its close button (toolkit-demo R51,
// R57). The application owns the window's object, which owns this.
#ifndef SOLIBRE_TOOLKIT_API_WINDOW_NODE_H_
#define SOLIBRE_TOOLKIT_API_WINDOW_NODE_H_

#include <cstdint>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include <solibre/toolkit/types.h>
#include <solibre/toolkit/undo_stack.h>
#include <solibre/toolkit/widget.h>

#include "core/events.h"
#include "core/toolkit_core.h"
#include "core/window_model.h"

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
    // The content leaves while the loop still knows the window's stack, which
    // its fields tell.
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
  [[nodiscard]] std::unique_ptr<UndoStack> &OwnStack() { return own_stack_; }
  /// The stack the window uses, none once it has gone: a document's goes
  /// before its window.
  [[nodiscard]] UndoStack *Stack() const {
    return Events() != nullptr ? stack_ : nullptr;
  }
  void SetStack(UndoStack &stack) { stack_ = &stack; }
  /// What tells the stack the window uses, none once it has gone.
  [[nodiscard]] StackEvents *Events() const {
    return core_->Stacks().StackAs<StackEvents>(model_.Id());
  }
  /// A field or text area left the window: its Typing steps go (R51).
  void FieldLeft(std::uint32_t node) override {
    if (StackEvents *events = Events()) {
      events->Forget(FieldKey{model_.Id(), node});
    }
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
    watchers_.push_back({std::move(life), std::move(watcher)});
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
    NodeState *node = model_.Find(static_cast<std::uint32_t>(focus));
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
    for (NodeState *node : model_.Root().Subtree()) {
      NodeEvents *events = node->Events();
      if (events != nullptr && events->TakesKeys() &&
          events->KeyPressed(key, core_->Now())) {
        return true;
      }
    }
    return false;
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
  UndoStack *stack_ = nullptr;
  // The window's own stack is destroyed after the content, whose fields tell
  // it they have left.
  std::unique_ptr<UndoStack> own_stack_;
  // After the model, so that it is destroyed first, while its parent lives.
  std::unique_ptr<Widget> content_;
  std::vector<Watcher> watchers_;
  bool closing_notified_ = false;
  // Last, so that what the window holds goes first.
  std::shared_ptr<void> held_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_API_WINDOW_NODE_H_
