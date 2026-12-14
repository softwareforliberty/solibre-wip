// One Files window's folder, history, rows and selection (desktop R54 to R56;
// files-app R8, R14, R16, R17, R20 to R22, R24, R27, R30), over a port that
// reads folders. No widget. Pure.
#ifndef SOLIBRE_FILES_CORE_BROWSER_H_
#define SOLIBRE_FILES_CORE_BROWSER_H_

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "files_ports.h"
#include "listing.h"
#include "places.h"

namespace solibre::files {

/// What a click or Enter on a row did (desktop R55, text-editor R17).
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Activation {
  enum class Kind : std::uint8_t {
    kNone,         ///< Nothing but, at most, the selection.
    kFolderShown,  ///< A folder was opened: the listing is another.
    kDocument      ///< A document was asked for: `path` is its path.
  };

  Kind kind = Kind::kNone;
  /// The document's path, valid UTF-8, when `kind` is `kDocument`.
  std::string path;

  /// Whether a folder was opened.
  [[nodiscard]] bool Shown() const { return kind == Kind::kFolderShown; }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// A button of the path bar (R14).
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Crumb {
  std::string label;
  /// The folder a click shows; empty for the `…` that stands for the folders
  /// left out, which is no button.
  std::string folder;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

class Browser {
 public:
  /// A browser on the home folder of `places`, which it never goes above,
  /// showing it as `source` reads it. `source` and `clock` outlive it.
  Browser(Places places, FolderSource &source, Clock &clock);

  /// The shown folder's path. For the Trash it is the Trash's `items/`.
  [[nodiscard]] const std::string &Path() const { return history_[at_]; }
  /// The shown folder's display name: a sidebar place's name, `Trash` for the
  /// Trash, else the folder's own, cut to fit a title.
  [[nodiscard]] std::string Title() const;
  /// The rows of the shown folder as the window's options show them, which
  /// stay valid, and unchanged, for as long as the caller holds them: a view
  /// keeps the ones its list was built for.
  [[nodiscard]] std::shared_ptr<const Arrangement> Shown() const {
    return shown_;
  }
  /// The text that takes the list's place, or empty.
  [[nodiscard]] const std::string &Message() const { return message_; }
  /// The selected row of `Shown()`, never the row of more items.
  [[nodiscard]] std::optional<std::size_t> SelectedRow() const {
    return selected_;
  }
  /// The place of the sidebar that is shown, if the folder is one.
  [[nodiscard]] std::optional<std::size_t> Place() const;
  /// Whether the shown folder is in the Trash.
  [[nodiscard]] bool ShowsTrash() const;

  /// The window's sort, hidden setting and filter.
  [[nodiscard]] const ViewOptions &Options() const { return options_; }
  /// A click on a header button (R21): sorts by `column` ascending, or
  /// reverses the sort when it is the sorted column. The selected entry stays
  /// selected.
  void SortBy(Column column);
  /// Shows or leaves out hidden entries (R24). The selected entry stays
  /// selected while it is shown, else none is.
  void SetHidden(bool hidden);
  /// Narrows the rows to the names that contain `filter` (R30), with the same
  /// rule for the selection. A change of folder empties it.
  void SetFilter(std::string filter);

  /// A click on a row, with its click count (desktop R73): selects it, and
  /// the second of a double click, a count of 2, opens it if it is a folder,
  /// or gives the path of a document. A link or other row, a document whose
  /// joined path isn't valid UTF-8, a row past the list's end and the row of
  /// more items give nothing.
  Activation Click(std::size_t row, std::uint32_t count);
  /// Enter: as the second of a double click, on the selected row.
  Activation Enter();
  /// Up and Down move the selection one row; Down with none selects the first
  /// row and Up the last, and each does nothing at its end. Whether the
  /// selection changed.
  bool Up();
  bool Down();
  /// Home and End select the first and the last row (R17). Whether the
  /// selection changed.
  bool First();
  bool Last();
  /// Page Up and Page Down move the selection by `rows`, at least 1, and stop
  /// at the ends; Page Down with none selected takes the first row and Page
  /// Up the last (R17). Whether the selection changed.
  bool PageUp(std::size_t rows);
  bool PageDown(std::size_t rows);
  /// Adds `text` to the search, which starts empty again when 1 second has
  /// passed by the clock since the last call, and selects the first row whose
  /// shown name starts with the search, ASCII letters compared without case
  /// (R16). With none the selection stays. Whether a row was selected.
  bool TypeAhead(const std::string &text);

  /// Shows the folder at `path`, adding it to the history, when it is the home
  /// folder or below it; whether it did. `..` and `.` segments are refused. A
  /// path that shows the Trash shows its `items/` or the folder below it (R8).
  bool ShowFolder(const std::string &path);
  /// The path of the selected row when it is a document that can be asked
  /// for: a document whose joined path is valid UTF-8.
  [[nodiscard]] std::optional<std::string> SelectedDocument() const;
  /// A click on a sidebar place, which is shown and added to the history. A
  /// place past the last is ignored.
  void ShowPlace(std::size_t place);
  /// Back and Forward move through the history, each doing nothing at its
  /// end, and read the folder again.
  void Back();
  void Forward();
  [[nodiscard]] bool CanGoBack() const { return at_ > 0; }
  [[nodiscard]] bool CanGoForward() const { return at_ + 1 < history_.size(); }

  /// Reads the shown folder again, keeping the history and the options, and
  /// selects the entry called `select` when it is among the rows, else the
  /// one selected before when it still is, else none (Own refresh).
  void Reload(const std::optional<std::string> &select = std::nullopt);
  /// Each folder of the history at or below `from` is now at the same path
  /// below `to`, as after a rename (R20). It reads nothing: the folder is the
  /// same one.
  void Follow(const std::string &from, const std::string &to);
  /// Each folder of the history at or below `folder` becomes `to`, as after a
  /// move to the Trash (R20); the shown folder is read again when it was one.
  void Leave(const std::string &folder, const std::string &to);

  /// The buttons of the path bar for the shown folder (R14): `Home` or
  /// `Trash`, then a folder each, the first and `…` and the last three when
  /// there are more than four.
  [[nodiscard]] std::vector<Crumb> Crumbs() const;
  /// The text of the Size column for the folder at `row`: `<n> items` (`1
  /// item`), `10,000+ items` or `—` when it can't be read, counting what the
  /// window shows, once for each read and setting (R27). Empty for a row that
  /// isn't a folder.
  [[nodiscard]] std::string CountText(std::size_t row);

  /// The pinned folders the sidebar shows (R19, R20), which the owner gives
  /// at the start and at each change.
  void SetPins(std::vector<std::string> pins);
  /// The sidebar's buttons: the places, the pinned folders, and the Trash
  /// when `with_trash`.
  [[nodiscard]] std::vector<SidebarButton> Sidebar(bool with_trash) const;

 private:
  void Show(std::string path);
  // Reads the shown folder, with the entry called `keep` selected when it is
  // among the rows, else none.
  void Load(const std::optional<std::string> &keep = std::nullopt);
  // Reads the shown folder after a change of folder: the filter is emptied
  // (R30) and no entry is selected.
  void Change();
  // The rows as the options show them, with the entry called `keep` selected
  // when it is among them, else none, and the message that takes the list's
  // place.
  void Rearrange(const std::optional<std::string> &keep);
  // The name of the selected row's entry.
  [[nodiscard]] std::optional<std::string> SelectedName() const;
  // The rows that can be selected: the entries, not the row of more items.
  [[nodiscard]] std::size_t Selectable() const;
  // Moves the selection to `row`, whether it changed.
  bool Select(std::size_t row);

  Places places_;
  FolderSource *source_;
  Clock *clock_;
  std::vector<std::string> history_;
  std::size_t at_ = 0;
  ViewOptions options_;
  std::shared_ptr<const Listing> listing_;
  std::shared_ptr<const Arrangement> shown_;
  // The words for a folder that can't be read, else empty.
  std::string unreadable_;
  std::string message_;
  std::optional<std::size_t> selected_;
  std::string search_;
  std::uint64_t searched_at_ = 0;
  // The count texts of the folders of this read, by name.
  std::map<std::string, std::string> counts_;
  std::vector<std::string> pins_;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_CORE_BROWSER_H_
