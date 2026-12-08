#include "browser.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include "files_ports.h"
#include "listing.h"

namespace solibre::files {

namespace {

// The folder of each place below the home folder, which is empty for home
// itself, and each place's display name.
constexpr std::array<std::string_view, kPlaces> kFolders{
    "", "desktop", "documents", "downloads", "music", "pictures", "videos"};
constexpr std::array<std::string_view, kPlaces> kNames{
    "Home", "Desktop", "Documents", "Downloads", "Music", "Pictures", "Videos"};

// The count of the click that opens a row (R55, R73): the second of a double
// click.
constexpr std::uint32_t kOpeningClick = 2;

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

std::string PlacePath(const std::string &home, std::size_t place) {
  return kFolders.at(place).empty() ? home : Joined(home, kFolders.at(place));
}

}  // namespace

std::string PlaceName(std::size_t place) {
  return place < kNames.size() ? std::string(kNames.at(place)) : std::string();
}

Browser::Browser(std::string home, FolderSource &source)
    : home_(std::move(home)), source_(&source), history_{home_} {
  Load();
}

std::string Browser::Title() const {
  if (const auto place = Place()) {
    return PlaceName(*place);
  }
  const std::string &path = Path();
  return DisplayName(std::string_view(path).substr(path.rfind('/') + 1));
}

std::optional<std::size_t> Browser::Place() const {
  for (std::size_t each = 0; each < kPlaces; ++each) {
    if (Path() == PlacePath(home_, each)) {
      return each;
    }
  }
  return std::nullopt;
}

// Reads the shown folder: its listing, or in its place the words for why not.
void Browser::Load() {
  message_.clear();
  selected_.reset();
  auto read = source_->Read(Path());
  if (!read) {
    listing_ = std::make_shared<const Listing>();
    message_ = "This folder can't be opened: " +
               std::error_code(read.error(), std::generic_category()).message();
    return;
  }
  listing_ = std::make_shared<const Listing>(*std::move(read));
  if (listing_->Rows().empty()) {
    message_ = "This folder is empty";
  }
}

// Adds a folder or place to the history after the shown one, dropping every
// later one (R55).
void Browser::Show(std::string path) {
  history_.resize(at_ + 1);
  history_.push_back(std::move(path));
  ++at_;
  Load();
}

std::size_t Browser::Selectable() const {
  const auto &rows = Rows();
  return !rows.empty() && rows.back().more ? rows.size() - 1 : rows.size();
}

bool Browser::ShowFolder(const std::string &path) {
  const bool below = path.starts_with(home_ + '/');
  if ((path != home_ && !below) || HasDotSegment(path)) {
    return false;
  }
  Show(path);
  return true;
}

std::optional<std::string> Browser::SelectedDocument() const {
  if (!selected_) {
    return std::nullopt;
  }
  const Row &row = Rows()[*selected_];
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
  const Row &row = Rows()[*selected_];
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

void Browser::ShowPlace(std::size_t place) {
  if (place < kPlaces) {
    Show(PlacePath(home_, place));
  }
}

void Browser::Back() {
  if (CanGoBack()) {
    --at_;
    Load();
  }
}

void Browser::Forward() {
  if (CanGoForward()) {
    ++at_;
    Load();
  }
}

}  // namespace solibre::files
