// One Files window (desktop Files window): a sidebar of the seven places, a
// toolbar and a content column of the shown folder's header row and list, or
// its message, built over the toolkit's public API and a `Browser`.
#ifndef SOLIBRE_FILES_FILES_WINDOW_H_
#define SOLIBRE_FILES_FILES_WINDOW_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>

// jscpd:ignore-start (each file names the toolkit headers it uses; toolkit.h
// lists all)
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

#include "browse/core/browser.h"
#include "browse/core/files_ports.h"
#include "browse/core/listing.h"

namespace solibre::files {

class FilesWindow {
 public:
  /// What a window tells its owner, which holds the window until the call.
  using Notify = std::function<void(FilesWindow &)>;

  /// A window of `application`, which is connected, on `home`, which `source`
  /// reads. The two outlive it. `on_closed` runs
  /// in the turn after the window closes, and `on_focused` when it gains the
  /// keyboard focus.
  FilesWindow(toolkit::Application &application, FolderSource &source,
              std::string home, Notify on_closed, Notify on_focused);
  FilesWindow(const FilesWindow &) = delete;
  FilesWindow &operator=(const FilesWindow &) = delete;
  FilesWindow(FilesWindow &&) = delete;
  FilesWindow &operator=(FilesWindow &&) = delete;
  ~FilesWindow() = default;

  /// Makes the window and shows the home folder; whether it could.
  [[nodiscard]] bool Open();
  /// Closes the window, as its close button does.
  void Close();

 private:
  // The widgets a built row holds, which a selection restyles in place.
  struct RowWidgets {
    toolkit::Button *line = nullptr;
    std::array<toolkit::Label *, 3> texts{};
  };
  // What one list holds: the listing it was built for, the rows built now and
  // the row styled as selected. The list's handlers keep it by `shared_ptr`,
  // and its `OnRowDropped` forgets a row's widgets.
  struct ListRecord {
    std::shared_ptr<const Listing> listing;
    std::map<std::uint32_t, RowWidgets> built;
    std::optional<std::size_t> styled;
  };

  static void StyleRow(const RowWidgets &widgets, bool selected);
  void BuildSidebar(toolkit::Container &root);
  void BuildToolbar();
  void Refresh();
  void RefreshAfter();
  void ShowContent();
  void ShowList();
  [[nodiscard]] std::unique_ptr<toolkit::Widget> BuildRow(
      const std::shared_ptr<ListRecord> &record, std::uint32_t at);
  void RowClicked(const std::shared_ptr<ListRecord> &record, std::uint32_t at,
                  std::uint32_t count);
  void Restyle();
  void OnKey(const toolkit::Key &key);

  toolkit::Application *application_;
  Notify on_closed_;
  Notify on_focused_;
  Browser browser_;
  toolkit::Window *window_ = nullptr;
  toolkit::Column *main_ = nullptr;
  toolkit::Label *title_ = nullptr;
  toolkit::Button *back_ = nullptr;
  toolkit::Button *forward_ = nullptr;
  std::array<toolkit::Button *, kPlaces> places_{};
  // The column of the header row and the list, or of the message, which is
  // replaced as a whole when the folder changes.
  toolkit::Column *content_ = nullptr;
  std::shared_ptr<ListRecord> record_;
  bool refreshing_ = false;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_FILES_WINDOW_H_
