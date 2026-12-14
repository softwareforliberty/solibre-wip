#include "files_app.h"

#include <algorithm>
#include <optional>
#include <vector>

namespace solibre::files {

const FilesApp::Window *FilesApp::Find(WindowId window) const {
  const auto found = std::ranges::find(recent_, window, &Window::id);
  return found == recent_.end() ? nullptr : &*found;
}

WindowId FilesApp::OpenFrom(WindowKind kind, WindowId from) {
  const WindowId window = next_++;
  recent_.insert(recent_.begin(),
                 Window{.id = window, .kind = kind, .from = from});
  return window;
}

WindowId FilesApp::Open() { return OpenFrom(WindowKind::kFolder, 0); }

WindowId FilesApp::OpenProperties(WindowId from) {
  const Window *const origin = Find(from);
  if (origin == nullptr || origin->kind != WindowKind::kFolder) {
    return 0;
  }
  return OpenFrom(WindowKind::kProperties, from);
}

WindowId FilesApp::OpenEmptyTrash(WindowId from) {
  const Window *const origin = Find(from);
  if (origin == nullptr || origin->kind != WindowKind::kFolder) {
    return 0;
  }
  return OpenFrom(WindowKind::kEmptyTrash, from);
}

void FilesApp::Focused(WindowId window) {
  const auto found = std::ranges::find(recent_, window, &Window::id);
  if (found != recent_.end()) {
    std::rotate(recent_.begin(), found, found + 1);
  }
}

void FilesApp::Closed(WindowId window) {
  std::erase_if(recent_,
                [window](const Window &each) { return each.id == window; });
}

std::optional<WindowId> FilesApp::CloseTarget() const {
  if (recent_.empty()) {
    return std::nullopt;
  }
  return recent_.front().id;
}

std::optional<WindowId> FilesApp::Target() const {
  for (const Window &each : recent_) {
    if (each.kind == WindowKind::kFolder) {
      return each.id;
    }
    if (Find(each.from) != nullptr) {
      return each.from;
    }
  }
  return std::nullopt;
}

std::optional<WindowKind> FilesApp::KindOf(WindowId window) const {
  const Window *const found = Find(window);
  if (found == nullptr) {
    return std::nullopt;
  }
  return found->kind;
}

}  // namespace solibre::files
