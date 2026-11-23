// A window's model and what the window's object has set to hear of it: what
// the worker tells it of its size and of its close button (toolkit-demo R51,
// R57). The application owns the window's object, which owns this.
#ifndef SOLIBRE_TOOLKIT_API_WINDOW_NODE_H_
#define SOLIBRE_TOOLKIT_API_WINDOW_NODE_H_

#include <cstdint>
#include <functional>
#include <memory>
#include <utility>

#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>

#include "core/events.h"
#include "core/toolkit_core.h"
#include "core/window_model.h"

namespace solibre::toolkit::detail {

class WindowNode final : public WindowEvents {
 public:
  /// A window of the `id` in the loop of `core`, which it registers.
  WindowNode(ToolkitCore &core, std::uint32_t id, WindowSpec spec)
      : core_(&core), model_(id, std::move(spec), this, core.Changes()) {
    core.Register(model_);
  }
  /// Takes the content out of the window and the window out of the loop.
  ~WindowNode() override { core_->Unregister(model_.Id()); }

  WindowNode(const WindowNode &) = delete;
  WindowNode &operator=(const WindowNode &) = delete;
  WindowNode(WindowNode &&) = delete;
  WindowNode &operator=(WindowNode &&) = delete;

  /// The window's model.
  [[nodiscard]] WindowModel &Model() { return model_; }
  /// The window's content, which it owns.
  [[nodiscard]] std::unique_ptr<Widget> &Content() { return content_; }

  /// Asks the loop to close the window at the end of the turn.
  void RequestClose() { core_->CloseWindow(model_.Id()); }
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
  /// Asks the close handler, and closes when there is none.
  [[nodiscard]] bool Close() override {
    if (!on_close_) {
      return true;
    }
    const auto handler = on_close_;
    return handler();
  }

 private:
  ToolkitCore *core_;
  std::function<bool()> on_close_;
  std::function<void(Size)> on_resized_;
  WindowModel model_;
  // After the model, so that it is destroyed first, while its parent lives.
  std::unique_ptr<Widget> content_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_API_WINDOW_NODE_H_
