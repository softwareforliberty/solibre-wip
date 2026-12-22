#include <solibre/file-chooser/browser.h>
// jscpd:ignore-start (a file names the headers it uses, as the include check
// asks)
#include <solibre/file-operations/entry_texts.h>
#include <solibre/file-operations/path_text.h>
#include <solibre/file-operations/places.h>
#include <solibre/file-operations/ports.h>

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <solibre/file-chooser/listing.h>
#include <solibre/file-chooser/sidebar.h>
// jscpd:ignore-end

namespace solibre::filechooser {

namespace {

// The count of the click that opens a row (R55, R73): the second of a double
// click.
constexpr std::uint32_t kOpeningClick = 2;

}  // namespace

bool Reaches(Reach reach, const fileoperations::Places &places,
             const std::string &path) {
  return reach == Reach::kWithTrash ||
         !fileoperations::AtOrBelow(path, places.trash);
}

Browser::Browser(fileoperations::Places places,
                 fileoperations::FolderSource &source, RowSelection &selection,
                 Reach reach)
    : places_(std::move(places)),
      source_(&source),
      selection_(&selection),
      reach_(reach),
      history_{places_.home} {
  Load();
}

std::string Browser::Title() const {
  if (const auto place = Place()) {
    return PlaceName(*place);
  }
  const std::string &path = Path();
  if (path == fileoperations::TrashItems(places_)) {
    return "Trash";
  }
  return fileoperations::DisplayName(
      std::string_view(path).substr(path.rfind('/') + 1));
}

std::optional<std::size_t> Browser::Place() const {
  for (std::size_t each = 0; each < fileoperations::kPlaces; ++each) {
    if (Path() == fileoperations::PlacePath(places_, each)) {
      return each;
    }
  }
  return std::nullopt;
}

bool Browser::ShowsTrash() const {
  return fileoperations::ShowsTrash(places_, Path());
}

// Without the Trash's reach the Trash folder's own entry, in the folder it is
// in, is no row (file-libraries R6).
void Browser::LeaveOutTheTrash(
    std::vector<fileoperations::Entry> &entries) const {
  if (reach_ == Reach::kWithTrash) {
    return;
  }
  const std::string_view trash = places_.trash;
  const std::size_t slash = trash.rfind('/');
  if (Path() != trash.substr(0, slash)) {
    return;
  }
  const std::string_view name = trash.substr(slash + 1);
  std::erase_if(entries, [name](const fileoperations::Entry &entry) {
    return entry.name == name;
  });
}

// Reads the shown folder: its listing, or in its place the words for why not.
void Browser::Load(const std::optional<std::string> &keep) {
  unreadable_.clear();
  counts_.clear();
  auto read = source_->Read(Path());
  if (read) {
    LeaveOutTheTrash(*read);
    listing_ = std::make_shared<const Listing>(*std::move(read),
                                               Path() == places_.home);
  } else if (ShowsTrash() && read.error() == ENOENT) {
    // The Trash folder is made when an entry is first moved there (R8).
    listing_ = std::make_shared<const Listing>();
  } else {
    listing_ = std::make_shared<const Listing>();
    unreadable_ =
        "This folder can't be opened: " +
        std::error_code(read.error(), std::generic_category()).message();
  }
  Rearrange(keep);
}

// Shows the folder at `at_` as a change of folder does: with the filter empty
// (R30) and nothing selected.
void Browser::Change() {
  options_.filter.clear();
  Load();
}

// Adds a folder or place to the history after the shown one, dropping every
// later one (R55).
void Browser::Show(std::string path) {
  history_.resize(at_ + 1);
  history_.push_back(std::move(path));
  ++at_;
  Change();
}

std::size_t Browser::Selectable() const { return shown_->Count(); }

bool Browser::ShowFolder(const std::string &path) {
  if (!Reaches(reach_, places_, path)) {
    return false;
  }
  const bool below = path.starts_with(places_.home + '/');
  if ((path != places_.home && !below) || !fileoperations::IsPlain(path)) {
    return false;
  }
  Show(fileoperations::TrashShown(places_, path));
  return true;
}

std::optional<std::string> Browser::SelectedDocument() const {
  const auto selected = SelectedRow();
  if (!selected) {
    return std::nullopt;
  }
  const Row &row = shown_->RowAt(*selected);
  std::string path = fileoperations::Join(Path(), row.name);
  // The whole path is tested, since the folders above the name may not be
  // valid UTF-8 either.
  if (row.kind != fileoperations::Kind::kDocument ||
      fileoperations::Printable(path) != path) {
    return std::nullopt;
  }
  return path;
}

Activation Browser::Click(std::size_t row, std::uint32_t count) {
  if (row >= Selectable()) {
    return {};
  }
  selection_->Select(row);
  return count == kOpeningClick ? Enter() : Activation{};
}

Activation Browser::Enter() {
  const auto selected = SelectedRow();
  if (!selected) {
    return {};
  }
  const Row &row = shown_->RowAt(*selected);
  std::string path = fileoperations::Join(Path(), row.name);
  if (row.kind == fileoperations::Kind::kFolder) {
    Show(std::move(path));
    return {.kind = Activation::Kind::kFolderShown, .path = {}};
  }
  if (auto document = SelectedDocument()) {
    return {.kind = Activation::Kind::kDocument, .path = *std::move(document)};
  }
  return {};
}

bool Browser::Up() {
  const std::size_t rows = Selectable();
  const auto selected = SelectedRow();
  if (rows == 0 || selected == 0) {
    return false;
  }
  selection_->Select(selected ? *selected - 1 : rows - 1);
  return true;
}

bool Browser::Down() {
  const std::size_t rows = Selectable();
  const auto selected = SelectedRow();
  if (rows == 0 || selected == rows - 1) {
    return false;
  }
  selection_->Select(selected ? *selected + 1 : 0);
  return true;
}

void Browser::Back() {
  if (CanGoBack()) {
    --at_;
    Change();
  }
}

void Browser::Forward() {
  if (CanGoForward()) {
    ++at_;
    Change();
  }
}

}  // namespace solibre::filechooser
