// Go to Folder, Back, Forward and Enclosing Folder as one view
// (file-libraries R6, R7; files-whole-filesystem R7): the path bar's slot,
// which holds the path bar or Go to Folder's field, and the moves through the
// browser's history.
#ifndef SOLIBRE_FILE_CHOOSER_NAVIGATION_H_
#define SOLIBRE_FILE_CHOOSER_NAVIGATION_H_

#include <cstdint>
#include <functional>
#include <memory>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/text_field.h>

#include <solibre/file-chooser/browser.h>
#include <solibre/file-chooser/go_to.h>
#include <solibre/file-chooser/path_bar.h>
#include <solibre/file-operations/ports.h>

namespace solibre::filechooser {

/// Why Go to Folder's field closed.
enum class Closing : std::uint8_t {
  /// Enter showed the folder.
  kEnter,
  /// Escape, or the owner closing the field.
  kEscape,
  /// The browser's folder changed some other way.
  kFolderChanged,
  /// The field lost the focus.
  kFocusLost,
};

/// Go to Folder, Back, Forward and Enclosing Folder over one browser, as one
/// view.
class Navigation {
 public:
  /// What the owner hears. Each may be empty.
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  // Plain values that the owner sets.
  struct Hooks {
    /// The browser moved, by Back, Forward, Enclosing or Enter: show it as it
    /// is.
    std::function<void()> shown;
    /// Enter named no folder it may show: why, and the text typed. The field
    /// stays open.
    std::function<void(const GoToRefusal &)> refused;
    /// The field closed, and why. The path bar is back in its place.
    std::function<void(Closing)> closed;
    /// What runs at the start of each handler of the field.
    std::function<void()> mark;
  };
  // NOLINTEND(misc-non-private-member-variables-in-classes)

  /// Navigation of `browser`, in the windows of `application`, whose slot
  /// holds `path_bar` or the field. Go to Folder's lookup reads `folders`.
  /// All outlive it.
  Navigation(toolkit::Application &application, Browser &browser,
             PathBar &path_bar, fileoperations::FolderSource &folders,
             Hooks hooks);
  Navigation(const Navigation &) = delete;
  Navigation &operator=(const Navigation &) = delete;
  Navigation(Navigation &&) = delete;
  Navigation &operator=(Navigation &&) = delete;
  ~Navigation();

  /// Makes `slot`, a row the owner placed and keeps, the path bar's place, and
  /// puts the path bar in it; whether it could.
  [[nodiscard]] bool Build(toolkit::Row &slot);

  /// Moves through the browser's history and tells `shown`.
  void Back();
  /// Moves forward in the browser's history and tells `shown`.
  void Forward();
  /// Shows the folder that holds the shown one, and tells `shown` when it
  /// moved (files-whole-filesystem R7).
  void Enclosing();

  /// Puts the field, holding the shown folder and focused, in the path bar's
  /// place. Never from a handler of the field.
  void OpenGoTo();
  /// Closes the field, going nowhere, and tells `closed(why)`. Nothing when
  /// it is not open. Never from a handler of the field.
  void CloseGoTo(Closing why);
  /// Whether the field is open.
  [[nodiscard]] bool GoToOpen() const { return field_ != nullptr; }

 private:
  // Enter in the field, after its handler returned.
  void Submit(std::uint64_t serial);
  void Mark() const;
  void Shown() const;
  void Later(std::uint64_t serial, std::function<void()> function);

  toolkit::Application *application_;
  Browser *browser_;
  PathBar *path_bar_;
  fileoperations::FolderSource *folders_;
  Hooks hooks_;
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
  toolkit::Row *slot_ = nullptr;
  toolkit::TextField *field_ = nullptr;
  std::uint64_t serial_ = 0;
};

}  // namespace solibre::filechooser

#endif  // SOLIBRE_FILE_CHOOSER_NAVIGATION_H_
