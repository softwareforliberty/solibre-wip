#include <solibre/file-chooser/browser.h>
#include <solibre/file-chooser/go_to.h>

#include <expected>
#include <string>
#include <string_view>

#include <solibre/file-operations/path_text.h>
#include <solibre/file-operations/places.h>
#include <solibre/file-operations/ports.h>

namespace solibre::filechooser {

namespace {

constexpr std::string_view kTilde = "~";

std::unexpected<GoToRefusal> Outside() {
  return std::unexpected(
      GoToRefusal{.reason = GoToReason::kOutsideHome, .path = {}});
}

std::unexpected<GoToRefusal> NoFolder(const std::string &path) {
  return std::unexpected(
      GoToRefusal{.reason = GoToReason::kNoFolder, .path = path});
}

// The path `text` names, which is absolute only when it is one: `~` and `~/p`
// are the home folder's, trailing `/`s are dropped (`/` is then empty, which
// is outside the home folder as `/` is).
std::string Parsed(std::string text, const fileoperations::Places &places) {
  while (text.ends_with('/')) {
    text.pop_back();
  }
  if (text == kTilde) {
    return places.home;
  }
  if (text.starts_with("~/")) {
    return places.home + text.substr(kTilde.size());
  }
  return text;
}

}  // namespace

std::string ShownText(const fileoperations::Places &places,
                      const std::string &path) {
  return std::string(kTilde) + path.substr(places.home.size());
}

std::expected<std::string, GoToRefusal> GoTo(
    const std::string &text, fileoperations::FolderSource &folders,
    const fileoperations::Places &places, Reach reach) {
  const std::string path = Parsed(text, places);
  if (!fileoperations::IsPlain(path) ||
      !fileoperations::AtOrBelow(path, places.home)) {
    return Outside();
  }
  const auto resolved = folders.Resolve(path);
  if (!resolved) {
    return NoFolder(path);
  }
  // The home folder may itself be reached through links.
  const std::string real_home =
      folders.Resolve(places.home)
          .transform(
              [](const fileoperations::Resolved &home) { return home.path; })
          .value_or(places.home);
  if (!fileoperations::AtOrBelow(resolved->path, real_home)) {
    return Outside();
  }
  if (!resolved->folder) {
    return NoFolder(path);
  }
  std::string folder = places.home + resolved->path.substr(real_home.size());
  if (!Reaches(reach, places, folder)) {
    return std::unexpected(
        GoToRefusal{.reason = GoToReason::kTrash, .path = {}});
  }
  return folder;
}

}  // namespace solibre::filechooser
