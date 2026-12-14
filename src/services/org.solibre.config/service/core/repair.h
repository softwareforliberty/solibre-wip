// What to do with one entry of a config's path (R24, R28, R76). Pure; no
// system call.
#ifndef SOLIBRE_CONFIG_SERVICE_CORE_REPAIR_H_
#define SOLIBRE_CONFIG_SERVICE_CORE_REPAIR_H_

#include <cstdint>

#include "ports.h"

namespace solibre::config {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// What an entry is: nothing at its path, a folder, a regular file, or
/// anything else, a symlink included.
enum class EntryKind : std::uint8_t { kNone, kFolder, kFile, kOther };

/// What `fstatat` found at an entry's path.
struct EntryFacts {
  EntryKind kind = EntryKind::kNone;
  Uid uid = 0;
  Uid gid = 0;
  std::uint32_t mode = 0;
};

/// What the entry should be, from the spec's Owners and modes.
struct EntryRule {
  EntryKind kind = EntryKind::kFolder;
  std::uint32_t mode = 0;
};

/// The owner and group the service's entries have: its own.
struct Owner {
  Uid uid = 0;
  Uid gid = 0;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

enum class Repair : std::uint8_t {
  /// The entry is as it should be.
  kNone,
  /// Make the missing entry.
  kCreate,
  /// Give the entry its mode.
  kChmod,
  /// Replace the entry by a copy that the service owns, moving the old one
  /// aside.
  kReplaceByCopy,
  /// Move the entry aside and make it again.
  kMoveAsideThenCreate,
  /// A reserved app folder that another owns: leave it as it is (R76).
  kLeave
};

/// How often one entry is repaired in one `Prepare`: a copy, its move aside
/// and rebuild, and one more for what the walk then finds.
inline constexpr int kRepairRounds = 3;

/// R24, R28 and R76: what to do with an entry. The wrong kind is moved aside
/// whoever owns it; the wrong owner or group is replaced by a copy, except for
/// a reserved app folder, which is left as it is; the wrong mode is fixed.
[[nodiscard]] Repair Decide(const EntryFacts &facts, const EntryRule &rule,
                            Owner owner, bool reserved_app_folder);

/// R24: what a repair becomes when its copy failed: the entry is moved aside
/// and rebuilt. Every other repair is as it was.
[[nodiscard]] Repair AfterFailedCopy(Repair repair);

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_SERVICE_CORE_REPAIR_H_
