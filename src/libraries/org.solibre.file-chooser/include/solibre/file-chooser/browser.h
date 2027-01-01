// One Files window's folder, history, rows and selection (desktop R54 to R56;
// files-app R8, R14, R16, R17, R20 to R22, R24, R27, R30), over a port that
// reads folders. No widget. Pure.
#ifndef SOLIBRE_FILE_CHOOSER_BROWSER_H_
#define SOLIBRE_FILE_CHOOSER_BROWSER_H_

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <solibre/file-chooser/listing.h>
#include <solibre/file-chooser/reach.h>
#include <solibre/file-chooser/sidebar.h>
#include <solibre/file-operations/places.h>
#include <solibre/file-operations/ports.h>

namespace solibre::filechooser {

// jscpd:ignore-start (a port class's deleted copies and virtual destructor)
/// What holds the selected row of the shown rows: the folder list's, which the
/// toolkit's list owns (toolkit-parts R6, R9). The browser reads and sets it
/// there, and keeps none of its own.
class RowSelection {
 public:
  RowSelection() = default;
  RowSelection(const RowSelection &) = delete;
  RowSelection &operator=(const RowSelection &) = delete;
  RowSelection(RowSelection &&) = delete;
  RowSelection &operator=(RowSelection &&) = delete;
  virtual ~RowSelection() = default;

  /// The selected row of the rows shown, or none.
  [[nodiscard]] virtual std::optional<std::size_t> Selected() const = 0;
  /// Selects `row` of the rows shown, or none.
  virtual void Select(std::optional<std::size_t> row) = 0;
  /// The rows shown are other rows now, and `row` of them is selected, or
  /// none: the list of the old rows is not asked again.
  virtual void Reset(std::optional<std::size_t> row) = 0;
};
// jscpd:ignore-end

/// What a click or Enter on a row did (desktop R55, text-editor R17).
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Activation {
  /// What the activation did.
  enum class Kind : std::uint8_t {
    kNone,         ///< Nothing but, at most, the selection.
    kFolderShown,  ///< A folder was opened: the listing is another.
    kDocument      ///< A document was asked for: `path` is its path.
  };

  /// What the click or Enter did.
  Kind kind = Kind::kNone;
  /// The document's path, valid UTF-8, when `kind` is `kDocument`.
  std::string path;

  /// Whether a folder was opened.
  [[nodiscard]] bool Shown() const { return kind == Kind::kFolderShown; }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// A segment of the path bar (R14), one for each folder from the root to the
/// shown one; the bar leaves out the middle ones of a long path.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Crumb {
  /// The text the segment shows.
  std::string label;
  /// The folder a click shows.
  std::string folder;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// One window's folder, history, rows and selection, over a port that reads
/// folders.
class Browser {
 public:
  /// A browser on the home folder of `places`, showing it as `source` reads
  /// it, and keeping the selected row in `selection`. The two outlive it. It
  /// shows what `reach` reaches, and no more.
  Browser(fileoperations::Places places, fileoperations::FolderSource &source,
          RowSelection &selection, Reach reach);

  /// The places the browser was made with.
  [[nodiscard]] const fileoperations::Places &Places() const { return places_; }
  /// What the browser reaches.
  [[nodiscard]] Reach GetReach() const { return reach_; }

  /// The shown folder's path. For the Trash it is the Trash's `items/`.
  [[nodiscard]] const std::string &Path() const { return history_[at_]; }
  /// The shown folder's display name: a sidebar place's name, `Trash` for the
  /// Trash, `Computer` for `/`, else the folder's own, cut to fit a title.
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
    return selection_->Selected();
  }
  /// Whether the shown folder could be read (R3).
  [[nodiscard]] bool Readable() const { return unreadable_.empty(); }
  /// Whether the shown folder could be changed when it was last read: the
  /// port's answer for it (files-whole-filesystem R11).
  [[nodiscard]] bool Writable() const { return writable_; }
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
  /// Sets the sort column and its direction outright (file-libraries R17), as
  /// a remembered window's record gives them. The selected entry stays
  /// selected.
  void SetSort(Column column, bool descending);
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
  /// As `Up`, one row down.
  bool Down();
  /// Shows the folder at `path`, adding it to the history, when the browser's
  /// reach reaches it; whether it did. `..` and `.` segments are refused. A
  /// path that shows the Trash shows its `items/` or the folder below it (R8).
  bool ShowFolder(const std::string &path);
  /// The path of the selected row when it is a document that can be asked
  /// for: a document whose joined path is valid UTF-8.
  [[nodiscard]] std::optional<std::string> SelectedDocument() const;
  /// Back and Forward move through the history, each doing nothing at its
  /// end, and read the folder again.
  void Back();
  /// As `Back`, one step forward in the history.
  void Forward();
  /// The folder that holds the shown one, when the window may show it: none at
  /// `/`, at the Trash's `items/`, and where the reach refuses the parent, such
  /// as the home folder at the home extent (files-whole-filesystem R7).
  [[nodiscard]] std::optional<std::string> Enclosing() const;
  /// Shows the enclosing folder, adding it to the history as a change of
  /// folder does, with the folder it came from selected; whether it did.
  bool ShowEnclosing();
  /// Whether `Back` has a folder to go to.
  [[nodiscard]] bool CanGoBack() const { return at_ > 0; }
  /// Whether `Forward` has a folder to go to.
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

  /// The crumbs of the path bar for the shown folder (R14): `Home` or
  /// `Trash`, or `Computer` for a folder outside the home folder, then a
  /// folder each.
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
  /// exactly when the browser's reach shows the Trash.
  [[nodiscard]] std::vector<SidebarButton> Sidebar() const;

 private:
  // Adds the folder at `path` to the history and reads it, with the entry
  // called `keep` selected when it is among the rows, else none.
  void Show(std::string path,
            const std::optional<std::string> &keep = std::nullopt);
  void LeaveOutTheTrash(std::vector<fileoperations::Entry> &entries) const;
  // Reads the shown folder, with the entry called `keep` selected when it is
  // among the rows, else none.
  void Load(const std::optional<std::string> &keep = std::nullopt);
  // Reads the shown folder after a change of folder: the filter is emptied
  // (R30) and no entry is selected, or the entry called `keep` when it is
  // among the rows.
  void Change(const std::optional<std::string> &keep = std::nullopt);
  // The rows as the options show them, with the entry called `keep` selected
  // when it is among them, else none, and the message that takes the list's
  // place.
  void Rearrange(const std::optional<std::string> &keep);
  // The name of the selected row's entry.
  [[nodiscard]] std::optional<std::string> SelectedName() const;
  // The rows that can be selected: the entries, not the row of more items.
  [[nodiscard]] std::size_t Selectable() const;

  fileoperations::Places places_;
  fileoperations::FolderSource *source_;
  RowSelection *selection_;
  Reach reach_;
  std::vector<std::string> history_;
  std::size_t at_ = 0;
  ViewOptions options_;
  std::shared_ptr<const Listing> listing_;
  std::shared_ptr<const Arrangement> shown_;
  // The words for a folder that can't be read, else empty.
  std::string unreadable_;
  // Whether the shown folder could be changed when it was last read.
  bool writable_ = false;
  std::string message_;
  // The count texts of the folders of this read, by name.
  std::map<std::string, std::string> counts_;
  std::vector<std::string> pins_;
};

}  // namespace solibre::filechooser

#endif  // SOLIBRE_FILE_CHOOSER_BROWSER_H_
