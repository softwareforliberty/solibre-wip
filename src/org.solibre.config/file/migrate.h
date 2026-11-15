// Migration: R34's chain of steps run over a stored document, on its KDL nodes
// so that a rename carries a whole group with its unknown nodes. Pure; no
// system call.
#ifndef SOLIBRE_CONFIG_FILE_MIGRATE_H_
#define SOLIBRE_CONFIG_FILE_MIGRATE_H_

#include <kdl.h>

#include <string>
#include <vector>

#include "core/schema.h"

namespace solibre::config {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// An operation that failed (R35): its name, as the spec writes it (`Rename`,
/// `Drop`, `MapEnum` or `Convert`), and the key path it failed at.
struct MigrationFailure {
  std::string operation;
  std::string path;
};

struct MigrateResult {
  /// The source with its `config` node migrated; `schema` is the schema's
  /// version. The source as it was when `no_step` is set.
  kdl::Document document;
  /// Each operation that failed, in the order they ran. The keys they touch
  /// take their defaults: a failed `Rename` leaves its source where it was,
  /// and any other failed operation removes its node.
  std::vector<MigrationFailure> failures;
  /// The schema has no step for the stored version (R34), or the source has
  /// no `config` node: nothing ran.
  bool no_step = false;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Runs the steps of `tree` from the one for `stored` upwards over the last
/// `config` node of `source`, each operation on the last node of each name in
/// its path only (R34, R35, Migrations). Every other node of the source, its
/// other top-level nodes and the `config` node's other properties are kept
/// (R36).
MigrateResult Migrate(kdl::Document source, const SchemaTree &tree, int stored);

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_FILE_MIGRATE_H_
