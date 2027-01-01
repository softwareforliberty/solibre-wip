#include <solibre/file-chooser/go_to.h>
#include <solibre/file-chooser/reach.h>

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

std::unexpected<GoToRefusal> NotPath() {
  return std::unexpected(
      GoToRefusal{.reason = GoToReason::kNotPath, .path = {}});
}

std::unexpected<GoToRefusal> NoFolder(const std::string &path) {
  return std::unexpected(
      GoToRefusal{.reason = GoToReason::kNoFolder, .path = path});
}

// The path `text` names, which is absolute only when it is one: `~` and `~/p`
// are the home folder's, trailing `/`s are dropped, but `/` itself stays (`//`
// is then empty, which is no path).
std::string Parsed(std::string text, const fileoperations::Places &places) {
  if (text.size() == 1 && text.front() == '/') {
    return text;
  }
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
  if (!fileoperations::AtOrBelow(path, places.home)) {
    return path;
  }
  return std::string(kTilde) + path.substr(places.home.size());
}

std::expected<std::string, GoToRefusal> GoTo(
    const std::string &text, fileoperations::FolderSource &folders,
    const fileoperations::Places &places, Reach reach) {
  const std::string path = Parsed(text, places);
  if (!fileoperations::IsRootOrPlain(path)) {
    return NotPath();
  }
  const bool whole = reach.extent == Extent::kWhole;
  if (!whole && !fileoperations::AtOrBelow(path, places.home)) {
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
  const bool inside = fileoperations::AtOrBelow(resolved->path, real_home);
  if (!whole && !inside) {
    return Outside();
  }
  if (!resolved->folder) {
    return NoFolder(path);
  }
  // Below the home folder the folder is named as Files names it, not by its
  // resolved path; outside it, by the resolved one.
  std::string folder =
      inside ? places.home + resolved->path.substr(real_home.size())
             : resolved->path;
  if (!Reaches(reach, places, folder)) {
    return std::unexpected(
        GoToRefusal{.reason = GoToReason::kTrash, .path = {}});
  }
  return folder;
}

}  // namespace solibre::filechooser
