// A refusal or failure of one of the operations (files-app R3 to R13, R15,
// R19), typed so that no core builds a line: the app turns it into Messages'
// text through its own texts. Pure.
#ifndef SOLIBRE_FILE_OPERATIONS_FAILURE_H_
#define SOLIBRE_FILE_OPERATIONS_FAILURE_H_

#include <cstddef>
#include <cstdint>
#include <string>

namespace solibre::fileoperations {

/// Which of Messages' lines a failure is, but R5's name rules.
enum class Reason : std::uint8_t {
  kMakeFolder,       ///< Couldn't make the folder <name>: <strerror>
  kRename,           ///< Couldn't rename <name>: <strerror>
  kMoveToTrash,      ///< Couldn't move <name> to the Trash: <strerror>
  kPutBack,          ///< Couldn't put back <name>: <strerror>
  kDuplicate,        ///< Couldn't duplicate <name>: <strerror>
  kPutBackNoFolder,  ///< Couldn't put back <name>: its folder is gone
  kPutBackTaken,     ///< Couldn't put back <name>: <name> is already there
  kTooBig,           ///< Couldn't duplicate <name>: over 64 MB or 1,000 items
  kSpecialFile,      ///< Couldn't duplicate <name>: it holds a special file
  kEmptyTrash,       ///< Couldn't delete <count> items in the Trash
  kUndoChanged       ///< Couldn't undo: <name> has changed
};

/// A refusal or failure, with what its line names.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that a core gives and the app's texts read.
struct Failure {
  /// Which of Messages' lines it is.
  Reason reason = Reason::kMakeFolder;
  /// The display name the line names.
  std::string name;
  /// The `errno` of the call that failed, for the reasons that give
  /// `<strerror>`; else 0.
  int error = 0;
  /// For `kEmptyTrash`, how many entries could not be deleted.
  std::size_t count = 0;

  /// Whether both name the same failure.
  bool operator==(const Failure &other) const = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

}  // namespace solibre::fileoperations

#endif  // SOLIBRE_FILE_OPERATIONS_FAILURE_H_
