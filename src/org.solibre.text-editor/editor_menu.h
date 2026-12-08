// Text Editor's File menu (text-editor R21, File menu): its items and
// shortcuts, and which of them act on a document window.
#ifndef SOLIBRE_TEXT_EDITOR_EDITOR_MENU_H_
#define SOLIBRE_TEXT_EDITOR_EDITOR_MENU_H_

#include <functional>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/menu.h>

#include "core/editor_state.h"

namespace solibre::texteditor {

class EditorMenu {
 public:
  /// What picking each item does.
  struct Handlers {
    std::function<void()> on_new;
    std::function<void()> on_open;
    std::function<void()> on_close_window;
    std::function<void()> on_save;
    std::function<void()> on_save_as;
  };

  /// A menu of `application`, which is connected, and which outlives it.
  EditorMenu(toolkit::Application &application, Handlers handlers)
      : application_(&application), handlers_(std::move(handlers)) {}

  /// Makes the `File` menu, its Close Window, Save and Save As… disabled;
  /// false when the toolkit refuses it.
  [[nodiscard]] bool Build();
  /// Enables the items that act on a document window as `state` says.
  void Update(const MenuState &state);

 private:
  toolkit::Application *application_;
  Handlers handlers_;
  toolkit::MenuItem *close_ = nullptr;
  toolkit::MenuItem *save_ = nullptr;
  toolkit::MenuItem *save_as_ = nullptr;
};

}  // namespace solibre::texteditor

#endif  // SOLIBRE_TEXT_EDITOR_EDITOR_MENU_H_
