// The one place the layout of the settings roots is spelt (R19, the spec's
// Definitions): the names of a config's folders and file, their absolute
// paths, and the names the service makes for its own use. Pure; no system call.
#ifndef SOLIBRE_CONFIG_SERVICE_CORE_LAYOUT_H_
#define SOLIBRE_CONFIG_SERVICE_CORE_LAYOUT_H_

#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "core/types.h"
#include "ports.h"

namespace solibre::config {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// The absolute paths of the two scope roots: the booted edition's and the
/// machine's.
struct ScopeRoots {
  std::string edition;
  std::string machine;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The layout, made once from the scope roots and passed to everything that
/// names a path: the files, the watcher, the loader and the registry.
class Layout {
 public:
  explicit Layout(ScopeRoots roots) : roots_(std::move(roots)) {}

  /// The absolute path of a scope's root.
  [[nodiscard]] const std::string &Root(Scope scope) const;

  /// The absolute paths of an address's app folder, version folder and config
  /// file, which the log lines name.
  [[nodiscard]] std::string AppPath(const Address &address) const;
  [[nodiscard]] std::string VersionPath(const Address &address) const;
  [[nodiscard]] std::string FilePath(const Address &address) const;

  /// The name of a version folder: the version in decimal.
  [[nodiscard]] static std::string VersionFolder(int version);
  /// The name of a config file: `<config-name>.kdl`.
  [[nodiscard]] static std::string FileName(std::string_view name);
  /// The names the service makes beside an entry, whose capital letter or
  /// extra extension no app id, version or config file name has (R19):
  /// `<name>.kdl.new` for a file and `<name>.Copy` for a folder.
  [[nodiscard]] static std::string StagingFile(std::string_view name);
  [[nodiscard]] static std::string StagingFolder(std::string_view name);

 private:
  ScopeRoots roots_;
};

/// The version a version folder's name gives: a decimal from 1 to 65535 with no
/// leading zero, or nothing.
[[nodiscard]] std::optional<int> VersionOfFolder(std::string_view name);

/// The config name a config file's name gives: a valid config name and `.kdl`,
/// or nothing.
[[nodiscard]] std::optional<std::string> ConfigNameOfFile(
    std::string_view name);

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_SERVICE_CORE_LAYOUT_H_
