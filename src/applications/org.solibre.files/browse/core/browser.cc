#include "browser.h"

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "files_ports.h"
#include "listing.h"
#include "places.h"

namespace solibre::files {

namespace {

// The count of the click that opens a row (R55, R73): the second of a double
// click.
constexpr std::uint32_t kOpeningClick = 2;

// The search starts empty again after this many milliseconds without a press
// (R16).
constexpr std::uint64_t kSearchMilliseconds = 1000;

// The most crumbs shown whole: with more, the first, `…` and the last three
// are (R14).
constexpr std::size_t kMostCrumbs = 4;
constexpr std::size_t kLastCrumbs = 3;
constexpr std::string_view kEllipsis = "\xE2\x80\xA6";
constexpr std::string_view kDash = "\xE2\x80\x94";

// The path of the folder called `name` in the folder `folder`.
std::string Joined(const std::string &folder, std::string_view name) {
  return (std::filesystem::path(folder) / name).string();
}

// Whether a segment of `path` is `.` or `..`, which would lead out of a folder
// the path starts in.
bool HasDotSegment(const std::string &path) {
  const std::filesystem::path as_path(path);
  return std::ranges::any_of(as_path, [](const std::filesystem::path &segment) {
    return segment == "." || segment == "..";
  });
}

// Whether `path` is `folder` or below it.
bool AtOrBelow(const std::string &path, const std::string &folder) {
  return path == folder || path.starts_with(folder + '/');
}

// `path` with the folder `from` it is at or below moved to `to`.
std::string Moved(const std::string &path, const std::string &from,
                  const std::string &to) {
  return to + path.substr(from.size());
}

// The text of a folder's entry count, over the cap when it holds more.
std::string CountOf(std::size_t count) {
  if (count > kMostEntries) {
    return "10,000+ items";
  }
  return count == 1 ? "1 item" : std::to_string(count) + " items";
}

}  // namespace

Browser::Browser(Places places, FolderSource &source, Clock &clock)
    : places_(std::move(places)),
      source_(&source),
      clock_(&clock),
      history_{places_.home} {
  Load();
}

std::string Browser::Title() const {
  if (const auto place = Place()) {
    return PlaceName(*place);
  }
  const std::string &path = Path();
  if (path == TrashItems(places_)) {
    return "Trash";
  }
  return DisplayName(std::string_view(path).substr(path.rfind('/') + 1));
}

std::optional<std::size_t> Browser::Place() const {
  for (std::size_t each = 0; each < kPlaces; ++each) {
    if (Path() == PlacePath(places_, each)) {
      return each;
    }
  }
  return std::nullopt;
}

bool Browser::ShowsTrash() const { return files::ShowsTrash(places_, Path()); }

void Browser::SortBy(Column column) {
  const auto keep = SelectedName();
  options_.descending = options_.column == column && !options_.descending;
  options_.column = column;
  Rearrange(keep);
}

void Browser::SetHidden(bool hidden) {
  const auto keep = SelectedName();
  options_.hidden = hidden;
  // What a folder's row counts depends on it.
  counts_.clear();
  Rearrange(keep);
}

void Browser::SetFilter(std::string filter) {
  const auto keep = SelectedName();
  options_.filter = std::move(filter);
  Rearrange(keep);
}

// Reads the shown folder: its listing, or in its place the words for why not.
void Browser::Load(const std::optional<std::string> &keep) {
  unreadable_.clear();
  counts_.clear();
  search_.clear();
  auto read = source_->Read(Path());
  if (read) {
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

void Browser::Rearrange(const std::optional<std::string> &keep) {
  shown_ = std::make_shared<const Arrangement>(Arrange(listing_, options_));
  selected_.reset();
  if (keep) {
    for (std::size_t row = 0; row < shown_->Count(); ++row) {
      if (shown_->RowAt(row).name == *keep) {
        selected_ = row;
        break;
      }
    }
  }
  message_ = unreadable_;
  if (unreadable_.empty() && shown_->Size() == 0) {
    if (!options_.filter.empty()) {
      message_ = "No items match";
    } else {
      message_ = ShowsTrash() ? "The Trash is empty" : "This folder is empty";
    }
  }
}

std::optional<std::string> Browser::SelectedName() const {
  if (!selected_) {
    return std::nullopt;
  }
  return shown_->RowAt(*selected_).name;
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

bool Browser::Select(std::size_t row) {
  if (selected_ == row) {
    return false;
  }
  selected_ = row;
  return true;
}

bool Browser::ShowFolder(const std::string &path) {
  const bool below = path.starts_with(places_.home + '/');
  if ((path != places_.home && !below) || HasDotSegment(path)) {
    return false;
  }
  Show(TrashShown(places_, path));
  return true;
}

std::optional<std::string> Browser::SelectedDocument() const {
  if (!selected_) {
    return std::nullopt;
  }
  const Row &row = shown_->RowAt(*selected_);
  std::string path = Joined(Path(), row.name);
  // The whole path is tested, since the folders above the name may not be
  // valid UTF-8 either.
  if (row.kind != Kind::kDocument || Printable(path) != path) {
    return std::nullopt;
  }
  return path;
}

Activation Browser::Click(std::size_t row, std::uint32_t count) {
  if (row >= Selectable()) {
    return {};
  }
  selected_ = row;
  return count == kOpeningClick ? Enter() : Activation{};
}

Activation Browser::Enter() {
  if (!selected_) {
    return {};
  }
  const Row &row = shown_->RowAt(*selected_);
  std::string path = Joined(Path(), row.name);
  if (row.kind == Kind::kFolder) {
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
  if (rows == 0 || selected_ == 0) {
    return false;
  }
  selected_ = selected_ ? *selected_ - 1 : rows - 1;
  return true;
}

bool Browser::Down() {
  const std::size_t rows = Selectable();
  if (rows == 0 || selected_ == rows - 1) {
    return false;
  }
  selected_ = selected_ ? *selected_ + 1 : 0;
  return true;
}

bool Browser::First() { return Selectable() != 0 && Select(0); }

bool Browser::Last() {
  const std::size_t rows = Selectable();
  return rows != 0 && Select(rows - 1);
}

bool Browser::PageUp(std::size_t rows) {
  const std::size_t count = Selectable();
  if (count == 0) {
    return false;
  }
  if (!selected_) {
    return Select(count - 1);
  }
  const std::size_t page = std::max<std::size_t>(rows, 1);
  return Select(*selected_ > page ? *selected_ - page : 0);
}

bool Browser::PageDown(std::size_t rows) {
  const std::size_t count = Selectable();
  if (count == 0) {
    return false;
  }
  if (!selected_) {
    return Select(0);
  }
  const std::size_t page = std::max<std::size_t>(rows, 1);
  return Select(std::min(*selected_ + page, count - 1));
}

bool Browser::TypeAhead(const std::string &text) {
  const std::uint64_t now = clock_->Steady();
  if (now - searched_at_ >= kSearchMilliseconds) {
    search_.clear();
  }
  searched_at_ = now;
  search_ += Lowered(text);
  for (std::size_t row = 0; row < shown_->Count(); ++row) {
    if (Lowered(shown_->RowAt(row).shown).starts_with(search_)) {
      selected_ = row;
      return true;
    }
  }
  return false;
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

void Browser::Reload(const std::optional<std::string> &select) {
  Load(select ? select : SelectedName());
}

void Browser::Follow(const std::string &from, const std::string &to) {
  for (std::string &path : history_) {
    if (AtOrBelow(path, from)) {
      path = Moved(path, from, to);
    }
  }
}

void Browser::Leave(const std::string &folder, const std::string &to) {
  const bool shown_left = AtOrBelow(Path(), folder);
  for (std::string &path : history_) {
    if (AtOrBelow(path, folder)) {
      path = to;
    }
  }
  if (shown_left) {
    Change();
  }
}

std::vector<Crumb> Browser::Crumbs() const {
  const bool trash = ShowsTrash();
  const std::string root = trash ? TrashItems(places_) : places_.home;
  std::vector<Crumb> crumbs{
      {.label = trash ? "Trash" : "Home", .folder = root}};
  std::string folder = root;
  const std::string below = Path().size() > root.size()
                                ? Path().substr(root.size() + 1)
                                : std::string();
  std::size_t start = 0;
  while (start < below.size()) {
    const std::size_t end = std::min(below.find('/', start), below.size());
    folder += '/' + below.substr(start, end - start);
    crumbs.push_back({.label = DisplayName(below.substr(start, end - start)),
                      .folder = folder});
    start = end + 1;
  }
  if (crumbs.size() > kMostCrumbs) {
    crumbs.erase(crumbs.begin() + 1, crumbs.end() - kLastCrumbs);
    crumbs.insert(crumbs.begin() + 1,
                  {.label = std::string(kEllipsis), .folder = {}});
  }
  return crumbs;
}

std::string Browser::CountText(std::size_t row) {
  if (row >= shown_->Count()) {
    return {};
  }
  const Row &entry = shown_->RowAt(row);
  if (entry.kind != Kind::kFolder) {
    return {};
  }
  const auto found = counts_.find(entry.name);
  if (found != counts_.end()) {
    return found->second;
  }
  const auto counted =
      source_->Count(Joined(Path(), entry.name), options_.hidden, kMostEntries);
  std::string text = counted ? CountOf(*counted) : std::string(kDash);
  counts_.emplace(entry.name, text);
  return text;
}

void Browser::SetPins(std::vector<std::string> pins) {
  pins_ = std::move(pins);
}

std::vector<SidebarButton> Browser::Sidebar(bool with_trash) const {
  return SidebarButtons(places_, pins_, with_trash);
}

}  // namespace solibre::files
