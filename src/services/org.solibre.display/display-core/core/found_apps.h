// The apps the core finds in the two applications folders at its start
// (desktop R6): what each bundle's listing and manifest make of it, the
// precedence between them, the limit of 16 and the dock order. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_FOUND_APPS_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_FOUND_APPS_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "document_format.h"
#include "manifest.h"

namespace solibre::display {

/// Which applications folder a bundle is in: the edition's, or the machine's
/// (`/applications/`, which wins a duplicate).
enum class BundleRoot : std::uint8_t { kEdition, kMachine };

/// The apps a core finds at most (desktop Limits), and the longest name of a
/// bundle folder.
inline constexpr std::size_t kMaxFoundApps = 16;
inline constexpr std::size_t kMaxBundleName = 128;
/// The app that is first in the dock.
inline constexpr std::string_view kFilesAppId = "org.solibre.files";

/// One entry of a root's listing, as the edge read it: the name, whether it
/// is a folder (a symlink is not), and its manifest's text or the problem
/// reading it gave.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the finding reads.
struct BundleEntry {
  BundleRoot root = BundleRoot::kEdition;
  std::string name;
  bool folder = false;
  std::expected<std::string, std::string> manifest;
};

/// The folders the roots are, for the lines that name paths.
struct RootPaths {
  std::string edition;
  std::string machine;
};

/// An app that was found.
struct FoundApp {
  std::string id;
  std::string name;
  std::string entry;
  /// Empty for none.
  std::string icon;
  BundleRoot root = BundleRoot::kEdition;
  /// The bundle's folder name, `<something>.app`.
  std::string folder;
  /// The bundle folder's path.
  std::string path;
  /// The formats the manifest's `opens` lists (text-editor R13, spreadsheet
  /// R31).
  DocumentFormats opens;
  /// Whether the manifest claims `rights="theme"` and the bundle is the
  /// edition's: the only claim the core honours (system-settings R7).
  bool theme_right = false;
  /// The manifest's About values (toolkit-parts R31).
  AboutKeys about{};
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The found apps, in dock order.
class FoundApps {
 public:
  FoundApps() = default;
  explicit FoundApps(std::vector<FoundApp> apps) : apps_(std::move(apps)) {}

  [[nodiscard]] std::size_t Size() const { return apps_.size(); }
  [[nodiscard]] const FoundApp &At(std::size_t index) const {
    return apps_.at(index);
  }
  [[nodiscard]] std::optional<std::size_t> IndexOf(std::string_view id) const;

 private:
  std::vector<FoundApp> apps_;
};

/// What the finding gave: the apps, and the lines to print.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the edge reads.
struct Found {
  FoundApps apps;
  std::vector<std::string> lines;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Applies R6 to the listing: each root's entries in byte order of their
/// names, edition first, skipping and printing as it says; the apps kept in
/// dock order, Files first, then by name without case, then by id.
[[nodiscard]] Found FindApps(std::vector<BundleEntry> entries,
                             const RootPaths &roots);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_FOUND_APPS_H_
