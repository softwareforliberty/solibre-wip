// Duplicate, an operation of `Operations` (files-app R11).
// jscpd:ignore-start (a file names the headers it uses, as the include check
// asks)
#include <cerrno>
#include <string>
#include <string_view>

#include <solibre/file-operations/entry_names.h>
#include <solibre/file-operations/failure.h>
#include <solibre/file-operations/operations.h>
#include <solibre/file-operations/path_text.h>
#include <solibre/file-operations/places.h>
#include <solibre/file-operations/ports.h>
// jscpd:ignore-end

namespace solibre::fileoperations {

namespace {

// What is added to a duplicate's name.
constexpr std::string_view kCopy = " copy";

}  // namespace

Outcome Operations::Duplicate(const std::string &path) {
  const std::string name = BaseName(path);
  if (ShowsTrash(places_, path)) {
    return Failed(Reason::kDuplicate, name, EPERM);
  }
  const auto described = files_->Describe(path);
  if (!described) {
    return Failed(Reason::kDuplicate, name, described.error());
  }
  if (described->entry.kind == Kind::kOther) {
    return Failed(Reason::kSpecialFile, name, 0);
  }
  const auto surveyed = files_->Survey(path, kMostCopyBytes, kMostCopyEntries);
  if (!surveyed) {
    return Failed(Reason::kDuplicate, name, surveyed.error());
  }
  if (surveyed->special) {
    return Failed(Reason::kSpecialFile, name, 0);
  }
  if (surveyed->over) {
    return Failed(Reason::kTooBig, name, 0);
  }
  const std::string folder = Parent(path);
  const std::string copy = NumberedName(
      name, described->entry.kind == Kind::kFolder, kCopy, kMostNameBytes,
      [this, &folder](const std::string &candidate) {
        return files_->Exists(Join(folder, candidate));
      });
  const std::string copy_path = Join(folder, copy);
  if (const auto copied = files_->Copy(path, copy_path); !copied) {
    return Failed(Reason::kDuplicate, name, copied.error());
  }
  if (const auto made = files_->Describe(copy_path)) {
    undo_->Keep("Duplicate",
                [this, step = Duplicated{.path = copy_path,
                                         .identity = made->identity}] {
                  return Reverse(step);
                });
  } else {
    // The earlier operation's undo no longer follows the last operation.
    undo_->Drop();
  }
  Outcome outcome;
  outcome.changed = {folder};
  outcome.select = copy;
  return outcome;
}

}  // namespace solibre::fileoperations
