// What Text Editor's document windows share: the closed notice a window
// posts.
#ifndef SOLIBRE_TEXT_EDITOR_WINDOW_PARTS_H_
#define SOLIBRE_TEXT_EDITOR_WINDOW_PARTS_H_

#include <memory>

#include <solibre/toolkit/application.h>

namespace solibre::texteditor {

/// Posts, to the end of the turn, `shared`'s `on_closed`, if its owner still
/// lives and has one.
template <typename Shared>
void PostClosed(toolkit::Application &application,
                const std::shared_ptr<Shared> &shared) {
  application.Post([shared] {
    if (shared->live && shared->handlers.on_closed) {
      shared->handlers.on_closed();
    }
  });
}

}  // namespace solibre::texteditor

#endif  // SOLIBRE_TEXT_EDITOR_WINDOW_PARTS_H_
