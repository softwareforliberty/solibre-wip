// Files' folder list as a view: the sidebar of places and the column of the
// shown folder's rows, or the message in their place, over a `Browser`. Files'
// window and Text Editor's Save and Open windows both show it.
#ifndef SOLIBRE_FILES_BROWSE_FOLDER_VIEW_H_
#define SOLIBRE_FILES_BROWSE_FOLDER_VIEW_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>

#include "core/browser.h"
#include "core/listing.h"

namespace solibre::files {

/// `units` logical units, for Files' views.
[[nodiscard]] inline toolkit::Metric Units(int units) {
  return toolkit::Metric::Units(units);
}

/// What a toolkit call that can fail gave, when a Files view goes on whatever
/// it says: every value the views set is the spec's own.
template <typename T>
void Ignore(const std::expected<T, toolkit::Error> & /*result*/) {}

/// The folder a Files window shows, and what is picked in it.
class FolderView {
 public:
  /// What the view tells its owner of a document: its path.
  using Activated = std::function<void(const std::string &path)>;
  /// What runs each time the view shows the browser as it is, before it
  /// builds the sidebar and the content, so the owner can follow the folder.
  using Shown = std::function<void()>;
  /// What runs after the selection may have changed: by a key, a click or
  /// Enter, and at each `Refresh`, which clears it.
  using Selected = std::function<void()>;

  /// A view of `browser`, in the windows of `application`, which is
  /// connected. The `folder` and `document` icons are those of the folder
  /// `icons`. The two outlive the view.
  FolderView(toolkit::Application &application, Browser &browser,
             std::string icons);
  FolderView(const FolderView &) = delete;
  FolderView &operator=(const FolderView &) = delete;
  FolderView(FolderView &&) = delete;
  FolderView &operator=(FolderView &&) = delete;
  ~FolderView() = default;

  /// Sets what runs when a document is activated (R17 of text-editor).
  void OnActivated(Activated handler) { activated_ = std::move(handler); }
  /// Sets what runs at each `Refresh`.
  void OnShown(Shown handler) { shown_ = std::move(handler); }
  /// Sets what runs after the selection may have changed.
  void OnSelected(Selected handler) { selected_ = std::move(handler); }

  /// Adds the sidebar and a column for the rest to `root`, a row, which the
  /// view doesn't own; whether it could. The owner may add to `Main()` before
  /// the first `Refresh`, which puts the content after it.
  [[nodiscard]] bool Build(toolkit::Container &root);
  /// The column beside the sidebar: valid after `Build`.
  [[nodiscard]] toolkit::Column &Main() { return *main_; }

  /// Shows the browser as it is: the sidebar's shown place and the content,
  /// a new column in the place of the old (desktop R54 to R56).
  void Refresh();
  /// A refresh after the handler that asked for it has returned, once however
  /// many handlers asked.
  void RefreshAfter();
  /// Up, Down and Return, which the owner hands the view of the keys its
  /// window hears.
  void OnKey(const toolkit::Key &key);
  /// Stops the view acting: the window is closed.
  void Close() { open_ = false; }

 private:
  // The widgets a built row holds, which a selection restyles in place.
  struct RowWidgets {
    toolkit::Button *line = nullptr;
    std::array<toolkit::Label *, 3> texts{};
  };
  // What one list holds: the rows it was built for, the rows built now and
  // the row styled as selected. The list's handlers keep it by `shared_ptr`,
  // and its `OnRowDropped` forgets a row's widgets.
  struct ListRecord {
    std::shared_ptr<const Arrangement> listing;
    std::map<std::uint32_t, RowWidgets> built;
    std::optional<std::size_t> styled;
  };

  static void StyleRow(const RowWidgets &widgets, bool selected);
  void BuildSidebar(toolkit::Container &root);
  void ShowContent();
  void ShowList();
  [[nodiscard]] std::unique_ptr<toolkit::Widget> BuildRow(
      const std::shared_ptr<ListRecord> &record, std::uint32_t at);
  void RowClicked(const std::shared_ptr<ListRecord> &record, std::uint32_t at,
                  std::uint32_t count);
  void Restyle();
  // Tells the owner the selection may have changed.
  void SelectionChanged() const;
  // What an activation asks for: a new folder shown, or a document told.
  void Follow(const Activation &activation);

  toolkit::Application *application_;
  Browser *browser_;
  std::string icons_;
  Activated activated_;
  Shown shown_;
  Selected selected_;
  bool open_ = true;
  toolkit::Column *main_ = nullptr;
  std::array<toolkit::Button *, kPlaces> places_{};
  // The column of the header row and the list, or of the message, which is
  // replaced as a whole when the folder changes.
  toolkit::Column *content_ = nullptr;
  std::shared_ptr<ListRecord> record_;
  bool refreshing_ = false;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_BROWSE_FOLDER_VIEW_H_
