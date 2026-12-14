// The New Image window (image-editor R17, New Image window): a width and a
// height, and Create.
#ifndef SOLIBRE_IMAGE_EDITOR_NEW_IMAGE_WINDOW_H_
#define SOLIBRE_IMAGE_EDITOR_NEW_IMAGE_WINDOW_H_

#include <functional>
#include <memory>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/text_field.h>
#include <solibre/toolkit/window.h>

namespace solibre::imageeditor {

/// The window that asks for a new image's size.
class NewImageWindow {
 public:
  /// What the window tells its owner.
  struct Handlers {
    /// Create was pressed with a valid size; the window has asked to close.
    std::function<void(int width, int height)> on_create;
    /// The window is closed, in the turn after.
    std::function<void()> on_closed;
  };

  NewImageWindow(toolkit::Application &application, Handlers handlers);
  NewImageWindow(const NewImageWindow &) = delete;
  NewImageWindow &operator=(const NewImageWindow &) = delete;
  NewImageWindow(NewImageWindow &&) = delete;
  NewImageWindow &operator=(NewImageWindow &&) = delete;
  ~NewImageWindow();

  /// Makes the window. False when the display refuses it.
  [[nodiscard]] bool Open();
  void Raise();
  /// Closes the window, doing nothing else.
  void Close();

 private:
  void Update();
  void Create();

  toolkit::Application *application_;
  Handlers handlers_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  toolkit::Window *window_ = nullptr;
  toolkit::TextField *width_ = nullptr;
  toolkit::TextField *height_ = nullptr;
  toolkit::Button *create_ = nullptr;
};

}  // namespace solibre::imageeditor

#endif  // SOLIBRE_IMAGE_EDITOR_NEW_IMAGE_WINDOW_H_
