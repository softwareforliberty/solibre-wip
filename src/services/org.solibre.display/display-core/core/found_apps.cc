#include "found_apps.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manifest.h"
#include "messages.h"

namespace solibre::display {

namespace {

constexpr char kSlash = '/';
constexpr std::string_view kManifestFile = "manifest.kdl";

std::string Join(std::string_view folder, std::string_view name) {
  std::string text(folder);
  text += kSlash;
  text += name;
  return text;
}

std::string Lowered(std::string_view text) {
  std::string lowered(text);
  std::ranges::transform(lowered, lowered.begin(), [](char each) {
    return each >= 'A' && each <= 'Z' ? static_cast<char>(each - 'A' + 'a')
                                      : each;
  });
  return lowered;
}

// What reading an entry made of it: an app, or nothing, with the line it
// printed.
std::optional<FoundApp> Read(const BundleEntry &entry, const std::string &root,
                             std::vector<std::string> &lines) {
  if (!entry.name.ends_with(".app")) {
    return std::nullopt;
  }
  const std::string path = Join(root, entry.name);
  const std::string manifest_path = Join(path, kManifestFile);
  if (!entry.folder) {
    lines.push_back(FileProblemMessage(path, "not a bundle folder"));
    return std::nullopt;
  }
  if (entry.name.size() > kMaxBundleName) {
    lines.push_back(FileProblemMessage(path, "name too long"));
    return std::nullopt;
  }
  if (!entry.manifest) {
    lines.push_back(FileProblemMessage(manifest_path, entry.manifest.error()));
    return std::nullopt;
  }
  auto parsed = ParseManifest(*entry.manifest);
  if (!parsed) {
    lines.push_back(FileProblemMessage(manifest_path, parsed.error()));
    return std::nullopt;
  }
  return FoundApp{
      .id = std::move(parsed->id),
      .name = std::move(parsed->name),
      .entry = std::move(parsed->entry),
      .icon = std::move(parsed->icon),
      .root = entry.root,
      .folder = entry.name,
      .path = path,
      .opens = parsed->opens,
      .theme_right = parsed->theme_right && entry.root == BundleRoot::kEdition,
      .about = std::move(parsed->about)};
}

// An app and what dock order sorts it by, each name lowered once.
struct Keyed {
  FoundApp app;
  bool not_files = true;
  std::string lowered;
};

bool DockBefore(const Keyed &a, const Keyed &b) {
  if (a.not_files != b.not_files) {
    return !a.not_files;
  }
  if (a.lowered != b.lowered) {
    return a.lowered < b.lowered;
  }
  return a.app.id < b.app.id;
}

// The apps the entries make, one for each id, in the order of the entries:
// when two have an id, the machine's wins over the edition's, and the other
// is a duplicate, which `found` says of.
std::vector<FoundApp> Kept(const std::vector<BundleEntry> &entries,
                           const RootPaths &roots, Found &found) {
  std::vector<FoundApp> kept;
  for (const BundleEntry &entry : entries) {
    const std::string &root =
        entry.root == BundleRoot::kEdition ? roots.edition : roots.machine;
    auto app = Read(entry, root, found.lines);
    if (!app) {
      continue;
    }
    const auto same = std::ranges::find(kept, app->id, &FoundApp::id);
    if (same == kept.end()) {
      kept.push_back(*std::move(app));
    } else if (same->root == BundleRoot::kEdition &&
               app->root == BundleRoot::kMachine) {
      // `/applications/` wins: the edition's is the one that is a duplicate.
      found.lines.push_back(FileProblemMessage(Join(same->path, kManifestFile),
                                               "duplicate app id"));
      *same = *std::move(app);
    } else {
      found.lines.push_back(FileProblemMessage(Join(app->path, kManifestFile),
                                               "duplicate app id"));
    }
  }
  return kept;
}

// The apps in the dock's order, without those over the limit, which `found`
// says of.
std::vector<FoundApp> Ordered(std::vector<FoundApp> kept, Found &found) {
  std::vector<Keyed> keyed;
  keyed.reserve(kept.size());
  for (FoundApp &app : kept) {
    const bool not_files = app.id != kFilesAppId;
    std::string lowered = Lowered(app.name);
    keyed.push_back({.app = std::move(app),
                     .not_files = not_files,
                     .lowered = std::move(lowered)});
  }
  std::ranges::sort(keyed, DockBefore);
  while (keyed.size() > kMaxFoundApps) {
    found.lines.push_back(FileProblemMessage(
        Join(keyed.back().app.path, kManifestFile), "too many apps"));
    keyed.pop_back();
  }
  std::vector<FoundApp> ordered;
  ordered.reserve(keyed.size());
  for (Keyed &each : keyed) {
    ordered.push_back(std::move(each.app));
  }
  return ordered;
}

}  // namespace

std::optional<std::size_t> FoundApps::IndexOf(std::string_view id) const {
  const auto found = std::ranges::find(apps_, id, &FoundApp::id);
  if (found == apps_.end()) {
    return std::nullopt;
  }
  return static_cast<std::size_t>(found - apps_.begin());
}

Found FindApps(std::vector<BundleEntry> entries, const RootPaths &roots) {
  Found found;
  std::ranges::stable_sort(
      entries, [](const BundleEntry &a, const BundleEntry &b) {
        return a.root != b.root ? a.root < b.root : a.name < b.name;
      });
  found.apps = FoundApps(Ordered(Kept(entries, roots, found), found));
  return found;
}

}  // namespace solibre::display
