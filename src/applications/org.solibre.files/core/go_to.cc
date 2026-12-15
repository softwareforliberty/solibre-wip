#include "go_to.h"

#include <expected>
#include <string>
#include <string_view>

#include "browse/core/files_ports.h"
#include "browse/core/places.h"
#include "failure.h"
#include "path_text.h"
#include "system_ports.h"

namespace solibre::files {

namespace {

constexpr std::string_view kTilde = "~";

std::unexpected<Failure> Outside() {
  return std::unexpected(Failure{.reason = Reason::kOutsideHome, .name = {}});
}

std::unexpected<Failure> NoFolder(const std::string &path) {
  return std::unexpected(Failure{.reason = Reason::kNoFolder, .name = path});
}

// The path `text` names, which is absolute only when it is one: `~` and `~/p`
// are the home folder's, trailing `/`s are dropped (`/` is then empty, which
// is outside the home folder as `/` is).
std::string Parsed(std::string text, const Places &places) {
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

std::string ShownText(const Places &places, const std::string &path) {
  return std::string(kTilde) + path.substr(places.home.size());
}

std::expected<std::string, Failure> GoTo(const std::string &text,
                                         FileSystem &files,
                                         const Places &places) {
  const std::string path = Parsed(text, places);
  if (!IsPlain(path) || !AtOrBelow(path, places.home)) {
    return Outside();
  }
  const auto resolved = files.Resolve(path);
  if (!resolved) {
    return NoFolder(path);
  }
  // The home folder may itself be reached through links.
  const std::string real_home =
      files.Resolve(places.home).value_or(places.home);
  if (!AtOrBelow(*resolved, real_home)) {
    return Outside();
  }
  const auto described = files.Describe(*resolved);
  if (!described || described->entry.kind != Kind::kFolder) {
    return NoFolder(path);
  }
  return places.home + resolved->substr(real_home.size());
}

}  // namespace solibre::files
