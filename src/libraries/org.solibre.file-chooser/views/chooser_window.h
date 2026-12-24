// One Save or Open window of the file-chooser library (file-libraries R5, R6):
// private to the library.
#ifndef SOLIBRE_FILE_CHOOSER_VIEWS_CHOOSER_WINDOW_H_
#define SOLIBRE_FILE_CHOOSER_VIEWS_CHOOSER_WINDOW_H_

#include <memory>
#include <string>
#include <vector>

#include <solibre/toolkit/application.h>

// jscpd:ignore-start (the library's entry headers, named as the chooser does)
#include <solibre/file-chooser/chooser.h>
#include <solibre/file-chooser/folder_chooser.h>
#include <solibre/file-chooser/pins_port.h>
#include <solibre/file-operations/ports.h>
// jscpd:ignore-end

namespace solibre::filechooser {

/// The windows open now, each of which asks to be told of a change in the
/// pinned folders while it is.
class OpenWindows {
 public:
  /// A window that is told of a change.
  class Window {
   public:
    Window() = default;
    Window(const Window &) = delete;
    Window &operator=(const Window &) = delete;
    Window(Window &&) = delete;
    Window &operator=(Window &&) = delete;
    virtual ~Window() = default;
    virtual void PinsChanged() = 0;
  };

  void Add(Window &window) { windows_.push_back(&window); }
  void Remove(const Window &window) { std::erase(windows_, &window); }
  void PinsChanged() {
    for (Window *window : windows_) {
      window->PinsChanged();
    }
  }

 private:
  std::vector<Window *> windows_;
};

/// A Save or Open window, made but not shown, that tells `answers`, reads the
/// pinned folders of `pins` (none when null) and registers itself in `open`
/// while it is shown.
[[nodiscard]] std::unique_ptr<FileChooser> MakeChooserWindow(
    toolkit::Application &application, fileoperations::FolderSource &source,
    std::string home, ChooserAnswers &answers, PinStore *pins,
    std::shared_ptr<OpenWindows> open);

}  // namespace solibre::filechooser

#endif  // SOLIBRE_FILE_CHOOSER_VIEWS_CHOOSER_WINDOW_H_
