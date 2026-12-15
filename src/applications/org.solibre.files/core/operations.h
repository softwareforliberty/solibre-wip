// Files' operations on the file system (files-app R3 to R13): New Folder,
// Rename, Move to Trash, Put Back, Empty Trash and Duplicate, each checking
// its rule, acting through the ports, keeping the one undo step and giving an
// `Outcome`; and Undo, which reverses the last of them. No widget, no system
// call. Pure.
#ifndef SOLIBRE_FILES_CORE_OPERATIONS_H_
#define SOLIBRE_FILES_CORE_OPERATIONS_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "browse/core/files_ports.h"
#include "browse/core/places.h"
#include "entry_names.h"
#include "failure.h"
#include "system_ports.h"

namespace solibre::files {

/// The most documents' bytes, and the most entries, that Duplicate copies
/// (R11).
inline constexpr std::uint64_t kMostCopyBytes = 64'000'000;
inline constexpr std::size_t kMostCopyEntries = 1000;

/// A folder that an operation moved from one path to another.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the owner reads.
struct FolderMove {
  std::string from;
  std::string to;
};

/// What an operation did, for the owner to show (design: One operation, one
/// outcome).
struct Outcome {
  /// The folders it changed, which each window showing one reads again.
  std::vector<std::string> changed;
  /// The name of the entry the windows showing a changed folder select.
  std::optional<std::string> select;
  /// Why it did nothing, or not all of it.
  std::optional<Failure> failure;
  /// The folder it renamed (R20).
  std::optional<FolderMove> renamed;
  /// The path of the folder it moved to the Trash (R20).
  std::optional<std::string> trashed_folder;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The step that undoes a New Folder: the folder, while it is the one made
/// and empty.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// The steps are plain values that the operations make and read.
struct MadeFolder {
  std::string path;
  Identity identity;
};

/// The step that undoes a Rename: the entry under its new name, while it is
/// the one renamed and its old name is free.
struct Renamed {
  std::string folder;
  std::string old_name;
  std::string new_name;
  Identity identity;
};

/// The step that undoes a Move to Trash: the Trash entry, while it is the one
/// moved.
struct Trashed {
  std::string trash_name;
  Identity identity;
};

/// The step that undoes a Duplicate: the copy, while it is the one made.
struct Duplicated {
  std::string path;
  Identity identity;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The one step of undo, of the last operation of all Files' windows.
using UndoStep = std::variant<MadeFolder, Renamed, Trashed, Duplicated>;

class Operations {
 public:
  /// Operations on `places`' home folder and Trash, through `files` and
  /// `records`, which the Trash's records are time-stamped by `clock`. All
  /// outlive it.
  Operations(FileSystem &files, TrashRecords &records, Clock &clock,
             Places places);

  /// Makes the folder `untitled folder`, numbered if taken, in `folder`, with
  /// the mode 0777 less the umask (R3).
  [[nodiscard]] Outcome NewFolder(const std::string &folder);

  /// The first rule `new_name` breaks as the name of the entry `old_name` of
  /// `folder`, if it breaks one; the old name is always valid (R5).
  [[nodiscard]] std::optional<NameRule> CheckName(const std::string &folder,
                                                  const std::string &old_name,
                                                  const std::string &new_name);

  /// Renames the entry `old_name` of `folder`, replacing nothing (R6). The old
  /// name does nothing.
  [[nodiscard]] Outcome Rename(const std::string &folder,
                               const std::string &old_name,
                               const std::string &new_name);

  /// Moves the entry at `path` to the Trash, writing its record (R7).
  [[nodiscard]] Outcome MoveToTrash(const std::string &path);

  /// Moves the Trash entry `name` back to its record's path (R9).
  [[nodiscard]] Outcome PutBack(const std::string &name);

  /// Deletes every Trash entry and its record; the entries it can't delete
  /// stay with their records, and are counted in the failure (R10).
  [[nodiscard]] Outcome EmptyTrash();

  /// Copies the entry at `path` beside it as its numbered name with ` copy`
  /// added (R11).
  [[nodiscard]] Outcome Duplicate(const std::string &path);

  /// Reverses the last operation while the file system is as it left it, else
  /// refuses; the step is gone either way (R13).
  [[nodiscard]] Outcome Undo();

  /// The undo item's title: `Undo New Folder`, `Undo Rename`,
  /// `Undo Move to Trash` or `Undo Duplicate`, or `Undo` with no step (R12).
  [[nodiscard]] std::string UndoTitle() const;
  /// Whether there is a step to undo.
  [[nodiscard]] bool CanUndo() const { return step_.has_value(); }

  /// How many entries the Trash holds, up to `kMostEntries`; nothing when it
  /// can't be read (R10).
  [[nodiscard]] std::optional<std::size_t> TrashCount();
  /// Whether the Trash holds an entry (R10).
  [[nodiscard]] bool TrashHolds();
  /// Whether the Trash entry `name` has a record that Put Back can follow
  /// (R9).
  [[nodiscard]] bool CanPutBack(const std::string &name);

 private:
  // Moves the entry at `path` to the Trash, as Move to Trash does; `undoable`
  // says whether it keeps the step that undoes it.
  [[nodiscard]] Outcome Trash(const std::string &path, bool undoable);
  // Writes the record of the entry at `path`, when it has one, and moves the
  // entry into the Trash as `trash_name`; a failed move leaves no record.
  [[nodiscard]] std::expected<void, int> PutInTrash(
      const std::string &path, const std::string &trash_name);
  // The reversal of each kind of step.
  [[nodiscard]] Outcome Reverse(const MadeFolder &step);
  [[nodiscard]] Outcome Reverse(const Renamed &step);
  [[nodiscard]] Outcome Reverse(const Trashed &step);
  [[nodiscard]] Outcome Reverse(const Duplicated &step);
  // The entry at `path`, when it is the one with `identity`.
  [[nodiscard]] std::optional<Described> Find(const std::string &path,
                                              const Identity &identity);
  [[nodiscard]] std::expected<void, int> MakeTrashFolders();
  // A failed outcome; `changed` are the folders it leaves for the windows
  // to read again, as an undo's refusal does when others changed them (R13).
  [[nodiscard]] static Outcome Failed(Reason reason, const std::string &name,
                                      int error,
                                      std::vector<std::string> changed = {});

  FileSystem *files_;
  TrashRecords *records_;
  Clock *clock_;
  Places places_;
  std::optional<UndoStep> step_;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_CORE_OPERATIONS_H_
