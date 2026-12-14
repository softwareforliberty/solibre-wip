// How a config's document is got, for an open and every reload alike: the
// repair walk, the read, R27's check, and what a missing or moved-aside file
// becomes (R24 to R29, R32 to R36). It reaches the disk only through `Files`.
// Pure; no system call.
#ifndef SOLIBRE_CONFIG_SERVICE_CORE_LOAD_H_
#define SOLIBRE_CONFIG_SERVICE_CORE_LOAD_H_

#include <kdl.h>

#include <cstdint>
#include <optional>

#include "core/schema.h"
#include "layout.h"
#include "ports.h"

namespace solibre::config {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// What one load found.
struct LoadOutcome {
  enum class Kind : std::uint8_t {
    /// The file's stamp is the last one given: nothing was read.
    kUnchanged,
    /// The file as it is, checked.
    kRead,
    /// A document the service made, which it writes at once: the file was
    /// missing, or moved aside (R24, R27, R28), or a migration made it (R33).
    kBuilt,
    /// The file exists and can't be read, or R27's move aside failed, so
    /// nothing is written over it (R41).
    kReadFailed,
    /// The repair walk failed: a scope root that is missing or not a folder
    /// (R40).
    kUnreachable
  };

  Kind kind = Kind::kUnchanged;
  /// For `kRead` and `kBuilt`.
  kdl::Document document;
  /// The file's stamp, for `kRead`.
  std::optional<Stamp> stamp;
  /// The errno, for `kReadFailed` and `kUnreachable`.
  int error = 0;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

class Loader {
 public:
  Loader(Files &files, const Layout &layout, Log &log)
      : files_(files), layout_(layout), log_(log) {}

  /// Loads `address` under `tree`. A file whose stamp is `last` isn't read
  /// again; with no `last`, it is read whatever its stamp.
  [[nodiscard]] LoadOutcome Load(const Address &address, const SchemaTree &tree,
                                 const std::optional<Stamp> &last);

 private:
  /// What a missing file becomes: the newest older version migrated, or the
  /// defaults (R33 to R36).
  [[nodiscard]] kdl::Document BuildMissing(const Address &address,
                                           const SchemaTree &tree);
  /// A file that was read: checked, or moved aside and rebuilt (R27).
  [[nodiscard]] LoadOutcome Check(const Address &address,
                                  const SchemaTree &tree, const FileText &read);

  // The ports outlive the loader, which `Configs` makes from them.
  // NOLINTBEGIN(cppcoreguidelines-avoid-const-or-ref-data-members)
  Files &files_;
  const Layout &layout_;
  Log &log_;
  // NOLINTEND(cppcoreguidelines-avoid-const-or-ref-data-members)
};

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_SERVICE_CORE_LOAD_H_
