// One Files window's folder, history, rows and selection (desktop R54 to R56),
// over a port that reads folders. No widget. Pure.
#ifndef SOLIBRE_FILES_CORE_BROWSER_H_
#define SOLIBRE_FILES_CORE_BROWSER_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "files_ports.h"
#include "listing.h"

namespace solibre::files {

/// The places of the sidebar: the home folder, then its six folders.
inline constexpr std::size_t kPlaces = 7;

/// The display name of a sidebar place (`Home`, `Desktop`, ...), or empty past
/// the last one.
[[nodiscard]] std::string PlaceName(std::size_t place);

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

class Browser {
 public:
  /// A browser on the home folder `home`, which it never goes above, showing
  /// it as `source` reads it. `source` outlives it.
  Browser(std::string home, FolderSource &source);

  /// The shown folder's path.
  [[nodiscard]] const std::string &Path() const { return history_[at_]; }
  /// The shown folder's display name: a sidebar place's name, else the
  /// folder's own, cut to fit a title.
  [[nodiscard]] std::string Title() const;
  /// The rows of the shown folder, none when it can't be read.
  [[nodiscard]] const std::vector<Row> &Rows() const {
    return listing_->Rows();
  }
  /// The listing of the shown folder, which stays valid, and unchanged, for
  /// as long as the caller holds it: a view keeps the one its list was built
  /// for.
  [[nodiscard]] std::shared_ptr<const Listing> Shown() const {
    return listing_;
  }
  /// The text that takes the list's place, or empty.
  [[nodiscard]] const std::string &Message() const { return message_; }
  [[nodiscard]] std::optional<std::size_t> Selected() const {
    return selected_;
  }
  /// The place of the sidebar that is shown, if the folder is one.
  [[nodiscard]] std::optional<std::size_t> Place() const;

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
  /// Shows the folder at `path`, adding it to the history, when it is the home
  /// folder or below it; whether it did. `..` and `.` segments are refused.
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

 private:
  void Show(std::string path);
  void Load();
  // The rows that can be selected: the entries, not the row of more items.
  [[nodiscard]] std::size_t Selectable() const;

  std::string home_;
  FolderSource *source_;
  std::vector<std::string> history_;
  std::size_t at_ = 0;
  std::shared_ptr<const Listing> listing_;
  std::string message_;
  std::optional<std::size_t> selected_;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_CORE_BROWSER_H_
