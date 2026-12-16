// An app bundle's `manifest.kdl` (desktop R5, Manifest): one `app` node, read
// into the app's identity. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_MANIFEST_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_MANIFEST_H_

#include <cstddef>
#include <expected>
#include <string>
#include <string_view>

#include "document_format.h"

namespace solibre::display {

/// A manifest is at most this many bytes.
inline constexpr std::size_t kMaxManifestBytes = 4096;

/// The About values a manifest gives (toolkit-parts R31), each empty when
/// absent.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the finding of apps reads.
struct AboutKeys {
  std::string version;
  std::string build;
  std::string developer;
  std::string summary;
  std::string copyright;
  std::string website;
  std::string support;
  std::string issues;
  std::string license;
  std::string credits;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What an app's manifest says.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the finding of apps reads.
struct Manifest {
  std::string id;
  std::string name;
  std::string entry;
  /// Empty for none.
  std::string icon;
  /// The formats `opens` lists (text-editor R13, spreadsheet R31).
  DocumentFormats opens;
  /// `rights="theme"` (system-settings R7): a claim, which the core honours
  /// only for a bundle of the edition.
  bool theme_right = false;
  AboutKeys about;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Reads the manifest, or gives the problem as the spec words it: `too
/// large`, the KDL parser's message, `missing <property>`, `invalid
/// <property>` (`invalid opens` for a value but a list of `text` and `csv`
/// separated by single spaces, none twice, `invalid rights` for one but
/// `theme`, `invalid <key>` for an About value out of its rule: 1 to its most
/// bytes of display text, and for `website`, `support` and `issues` a start
/// of `https://`), `unknown property <name>` or `malformed node`.
[[nodiscard]] std::expected<Manifest, std::string> ParseManifest(
    std::string_view text);

/// Whether `id` is a bundle id: two or more labels of `[a-z0-9]+(-[a-z0-9]+)*`
/// joined by `.`.
[[nodiscard]] bool IsBundleId(std::string_view id);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_MANIFEST_H_
