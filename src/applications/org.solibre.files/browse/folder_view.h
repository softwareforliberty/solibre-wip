// Files' folder list as a view: the sidebar of places and the column of the
// shown folder's rows, or the message in their place, over a `Browser`. Files'
// window and Text Editor's Save and Open windows both show it.
#ifndef SOLIBRE_FILES_BROWSE_FOLDER_VIEW_H_
#define SOLIBRE_FILES_BROWSE_FOLDER_VIEW_H_

// jscpd:ignore-start (a header names the headers it uses, as its source does)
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
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/list.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/scroll_view.h>
#include <solibre/toolkit/text_field.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>

#include "core/browser.h"
#include "core/listing.h"
#include "core/places.h"
#include "list_selection.h"
// jscpd:ignore-end

namespace solibre::files {

/// `units` logical units, for Files' views.
[[nodiscard]] inline toolkit::Metric Units(int units) {
  return toolkit::Metric::Units(units);
}

/// What a toolkit call that can fail gave, when a Files view goes on whatever
/// it says: every value the views set is the spec's own.
template <typename T>
void Ignore(const std::expected<T, toolkit::Error> & /*result*/) {}

/// A label of `text` in the body font and `colour`, a colour of the theme.
[[nodiscard]] std::unique_ptr<toolkit::Label> BodyLabel(const std::string &text,
                                                        const char *colour);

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

  /// What the owner asks the view to show beyond a Save or Open window's.
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  // Plain values that the owner sets.
  struct Features {
    /// The Modified column (R23).
    bool modified_column = false;
    /// The sidebar's Trash place (R8).
    bool trash_place = false;
  };
  // NOLINTEND(misc-non-private-member-variables-in-classes)
  /// What the view runs at the start of each handler it sets, so the owner
  /// can note the start of the event loop's turn (Q2).
  using TurnMark = std::function<void()>;

  /// A view of `browser`, in the windows of `application`, which is
  /// connected, whose `selection` is the one the browser was made with. The
  /// icons are those of the folder `icons`. The three outlive the view. `mark`
  /// may be empty.
  FolderView(toolkit::Application &application, Browser &browser,
             ListSelection &selection, std::string icons, Features features,
             TurnMark mark);
  FolderView(const FolderView &) = delete;
  FolderView &operator=(const FolderView &) = delete;
  FolderView(FolderView &&) = delete;
  FolderView &operator=(FolderView &&) = delete;
  ~FolderView() = default;

  /// Turns the list's keys and type-ahead on or off for the lists built from
  /// now on (toolkit-parts R7, R8, R9): Home, End, Page Up and Page Down, and a
  /// search by the rows' names. Off by default.
  void SetListKeys(bool on) { list_keys_ = on; }
  /// Sets what runs when a document is activated (R17 of text-editor).
  void OnActivated(Activated handler) { activated_ = std::move(handler); }
  /// Sets what runs at each `Refresh`.
  void OnShown(Shown handler) { shown_ = std::move(handler); }
  /// Sets what runs after the selection may have changed.
  void OnSelected(Selected handler) { selected_ = std::move(handler); }
  /// What runs at a click on a row, before the browser acts on it: the row
  /// of the arrangement, the click's count and whether the row was the
  /// selected one before it (R4).
  using ClickedRow = std::function<void(std::size_t row, std::uint32_t count,
                                        bool was_selected)>;
  void OnRowClicked(ClickedRow handler) { clicked_ = std::move(handler); }
  /// Sets what runs when the list drops the row that holds the field, as
  /// when it scrolls away from it: the field is gone, with its row's widgets
  /// (R6).
  void OnFieldDropped(std::function<void()> handler) {
    field_dropped_ = std::move(handler);
  }

  /// Adds the sidebar and a column for the rest to `root`, a row, which the
  /// view doesn't own; whether it could. The owner may add to `Main()` before
  /// the first `Refresh`, which puts the content after it.
  [[nodiscard]] bool Build(toolkit::Container &root);
  /// The column beside the sidebar: valid after `Build`.
  [[nodiscard]] toolkit::Column &Main() { return *main_; }

  /// Builds the sidebar's buttons again from `Browser::Sidebar`, after the
  /// owner's `Browser::SetPins`. Never from a sidebar button's own handler.
  void RebuildSidebar();

  /// Shows the browser as it is: the sidebar's shown place and the content,
  /// a new column in the place of the old (desktop R54 to R56).
  void Refresh();
  /// A refresh after the handler that asked for it has returned, once however
  /// many handlers asked.
  void RefreshAfter();
  /// Up and Down, and Return when `with_return`, which the owner hands the
  /// view of the keys its window hears. Home, End, the pages and the search
  /// are the list's, when `SetListKeys` is on.
  void OnKey(const toolkit::Key &key, bool with_return);
  /// Opens the selected row as a second click does (R45): a folder is shown,
  /// a document is told to `OnActivated`'s handler; nothing with no row
  /// selected.
  void OpenSelected();
  /// Restyles the selected row, scrolls the list to it (R38) and tells the
  /// owner the selection may have changed. For what changes the selection
  /// outside the view's own handlers.
  void ShowSelection();
  /// Swaps the selected row's button for a row of the same look with a field
  /// holding `text` in the name's place, and asks for its focus (R4, R37);
  /// the field, or null when no row is selected or it isn't built, as when
  /// it is scrolled out of view: call `ShowSelection`, and again after the
  /// turn. Closes a field already open. Never from a handler of the row.
  [[nodiscard]] toolkit::TextField *OpenField(const std::string &text);
  /// Swaps the field's row back for the row's button. Nothing when no field
  /// is open. Never from a handler of the field.
  void CloseField();
  /// Stops the view acting: the window is closed.
  void Close();

 private:
  // The widgets a built row holds, which a selection restyles in place.
  struct RowWidgets {
    toolkit::Row *holder = nullptr;
    toolkit::Button *line = nullptr;
    // The name, the kind, the size and the modified time.
    std::array<toolkit::Label *, 4> texts{};
  };
  // What one list holds: the rows it was built for, the rows built now and
  // the row styled as selected. The list's handlers keep it by `shared_ptr`,
  // and its `OnRowDropped` forgets a row's widgets.
  struct ListRecord {
    toolkit::List *list = nullptr;
    std::shared_ptr<const Arrangement> listing;
    std::map<std::uint32_t, RowWidgets> built;
    std::optional<std::size_t> styled;
  };

  // The row that holds the field: its holder, the row that replaced the
  // button, and the field.
  struct FieldRow {
    std::uint32_t row = 0;
    toolkit::Row *holder = nullptr;
    toolkit::Row *shown = nullptr;
    toolkit::TextField *field = nullptr;
  };

  static void StyleRow(const RowWidgets &widgets, bool selected);
  void BuildSidebar(toolkit::Container &root);
  void BuildPlaces();
  void StyleSidebar();
  void ShowContent();
  void BuildHeader();
  void ShowList();
  // What the list's keys selected: the row never is the row of more items.
  void ListSelected(const std::shared_ptr<ListRecord> &record,
                    std::uint32_t row);
  [[nodiscard]] std::unique_ptr<toolkit::Widget> BuildRow(
      const std::shared_ptr<ListRecord> &record, std::uint32_t at);
  [[nodiscard]] std::array<toolkit::Label *, 4> AddParts(
      toolkit::Container &parent, const Row &row, const std::string &size,
      const toolkit::TextField *field);
  [[nodiscard]] std::unique_ptr<toolkit::Button> BuildLine(
      const std::shared_ptr<ListRecord> &record, std::uint32_t at);
  [[nodiscard]] std::string SizeOf(const ListRecord &record,
                                   std::uint32_t at) const;
  void HandleRowClick(const std::shared_ptr<ListRecord> &record,
                      std::uint32_t at, std::uint32_t count);
  void Restyle();
  // Tells the owner the selection may have changed.
  void SelectionChanged() const;
  // Runs the owner's turn mark, at the start of a handler.
  void Mark() const;
  // What an activation asks for: a new folder shown, or a document told.
  void Follow(const Activation &activation);

  toolkit::Application *application_;
  Browser *browser_;
  ListSelection *selection_;
  std::string icons_;
  Features features_;
  TurnMark mark_;
  Activated activated_;
  Shown shown_;
  Selected selected_;
  ClickedRow clicked_;
  std::function<void()> field_dropped_;
  std::optional<FieldRow> field_row_;
  bool open_ = true;
  bool list_keys_ = false;
  toolkit::Column *main_ = nullptr;
  // The sidebar's buttons, and the buttons that show them.
  toolkit::Column *places_column_ = nullptr;
  std::vector<SidebarButton> places_;
  std::vector<toolkit::Button *> place_buttons_;
  // The column of the header row and the list, or of the message, which is
  // replaced as a whole when the folder changes.
  toolkit::Column *content_ = nullptr;
  std::shared_ptr<ListRecord> record_;
  bool refreshing_ = false;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_BROWSE_FOLDER_VIEW_H_
