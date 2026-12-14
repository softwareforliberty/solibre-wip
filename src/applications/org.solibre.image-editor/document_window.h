// One document's window (image-editor R18 to R23, R31, R32, Document window):
// the tool strip, the canvas and the bottom bar over one `ImageDocument`.
#ifndef SOLIBRE_IMAGE_EDITOR_DOCUMENT_WINDOW_H_
#define SOLIBRE_IMAGE_EDITOR_DOCUMENT_WINDOW_H_

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/color_well.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/slider.h>
#include <solibre/toolkit/switch.h>
#include <solibre/toolkit/window.h>

#include "canvas_view.h"
#include "core/image_document.h"
#include "core/tool.h"
#include "core/zoom.h"

namespace solibre::imageeditor {

/// One document's window.
class DocumentWindow {
 public:
  /// What a window tells its owner. Each runs on the thread of the event
  /// loop, and none after the owner has destroyed the window.
  struct Handlers {
    /// The close button or Super+W was pressed: the window stays until the
    /// owner calls `Close`.
    std::function<void()> on_close_asked;
    /// The window gained the keyboard focus.
    std::function<void()> on_focused;
    /// The document is edited, or is the saved one again.
    std::function<void(bool edited)> on_edited;
    /// A drag had no memory and was taken back: `message` says so, and the
    /// document is unchanged (R50).
    std::function<void(const std::string &message)> on_notice;
    /// In the turn after `Close`, when the owner may destroy the window.
    std::function<void()> on_closed;
    /// Undo, Redo or the zoom may have changed.
    std::function<void()> on_changed;
  };

  /// A window over `document`, of `application`, which is connected.
  DocumentWindow(toolkit::Application &application, ImageDocument document,
                 Handlers handlers);
  DocumentWindow(const DocumentWindow &) = delete;
  DocumentWindow &operator=(const DocumentWindow &) = delete;
  DocumentWindow(DocumentWindow &&) = delete;
  DocumentWindow &operator=(DocumentWindow &&) = delete;
  /// Stops the handlers the toolkit keeps from running.
  ~DocumentWindow();

  /// Makes the window titled `title`. False when the display refuses it.
  [[nodiscard]] bool Open(const std::string &title);
  void SetTitle(const std::string &title);
  void Raise();
  void Close();

  [[nodiscard]] const ImageDocument &Document() const { return document_; }
  [[nodiscard]] bool Edited() const { return document_.Edited(); }
  [[nodiscard]] bool CanUndo() const { return document_.CanUndo(); }
  [[nodiscard]] bool CanRedo() const { return document_.CanRedo(); }
  [[nodiscard]] Zoom GetZoom() const { return zoom_; }

  /// Menu commands, each doing nothing during a drag.
  void Undo();
  void Redo();
  void ClearCanvas();
  void SetZoom(Zoom zoom);
  /// Ends a drag as its release would. The document's Edited then, or none
  /// when no drag was on.
  [[nodiscard]] std::optional<bool> EndDrag();
  /// The document's pixels were written: it is saved.
  void Saved();

 private:
  void BuildContent(toolkit::Window &window);
  void OnPointer(const toolkit::PointerEvent &event);
  void Apply(const DragUpdate &update, toolkit::PointerButton button);
  void Finish(const DragUpdate &update);
  void Redisplay(const std::optional<PixelRect> &dirty);
  void ChooseTool(Tool tool);
  void UpdateControls();
  void NotifyEdited();

  toolkit::Application *application_;
  ImageDocument document_;
  Handlers handlers_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  toolkit::Window *window_ = nullptr;
  std::unique_ptr<CanvasView> view_;
  Tool tool_ = Tool::kBrush;
  DrawSettings settings_;
  Rgb secondary_{255, 255, 255};
  Zoom zoom_ = Zoom::k100;
  bool last_edited_ = false;
  toolkit::PointerButton drag_button_ = toolkit::PointerButton::kLeft;
  std::vector<toolkit::Button *> tool_buttons_;
  toolkit::Slider *size_ = nullptr;
  toolkit::Label *size_label_ = nullptr;
  toolkit::Switch *filled_ = nullptr;
  toolkit::ColorWell *primary_well_ = nullptr;
  toolkit::ColorWell *secondary_well_ = nullptr;
  toolkit::Label *zoom_label_ = nullptr;
};

}  // namespace solibre::imageeditor

#endif  // SOLIBRE_IMAGE_EDITOR_DOCUMENT_WINDOW_H_
