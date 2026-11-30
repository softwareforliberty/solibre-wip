#include "files_app.h"

#include <algorithm>
#include <optional>
#include <vector>

namespace solibre::files {

std::optional<WindowId> FilesApp::Open() {
  if (!CanOpen()) {
    return std::nullopt;
  }
  const WindowId window = next_++;
  recent_.insert(recent_.begin(), window);
  return window;
}

void FilesApp::Focused(WindowId window) {
  const auto found = std::ranges::find(recent_, window);
  if (found != recent_.end()) {
    std::rotate(recent_.begin(), found, found + 1);
  }
}

void FilesApp::Closed(WindowId window) { std::erase(recent_, window); }

std::optional<WindowId> FilesApp::CloseTarget() const {
  if (recent_.empty()) {
    return std::nullopt;
  }
  return recent_.front();
}

}  // namespace solibre::files
