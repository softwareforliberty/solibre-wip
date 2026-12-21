// The Trash's operations of `Operations` (files-app R7 to R10): Move to Trash,
// Put Back and Empty Trash, and what they ask of the Trash.
// jscpd:ignore-start (a file names the headers it uses, as the include check
// asks)
#include <array>
#include <cerrno>
#include <cstddef>
#include <expected>
#include <limits>
#include <optional>
#include <string>

#include <solibre/file-operations/entry_names.h>
#include <solibre/file-operations/entry_texts.h>
#include <solibre/file-operations/failure.h>
#include <solibre/file-operations/operations.h>
#include <solibre/file-operations/path_text.h>
#include <solibre/file-operations/places.h>
#include <solibre/file-operations/ports.h>
#include <solibre/file-operations/trash.h>
// jscpd:ignore-end

namespace solibre::fileoperations {

namespace {

// Whether `path` is valid UTF-8, which a record's KDL can hold.
bool IsUtf8(const std::string &path) { return Printable(path) == path; }

}  // namespace

std::expected<void, int> Operations::MakeTrashFolders() {
  // The user's `library` folder, which nothing else makes, is the Trash's
  // parent.
  const std::array<std::string, 4> folders{Parent(places_.trash), places_.trash,
                                           TrashItems(places_),
                                           TrashRecordsFolder(places_)};
  for (const std::string &folder : folders) {
    const auto made = files_->MakeFolder(folder, Privacy::kPrivate);
    if (!made && made.error() != EEXIST) {
      return made;
    }
  }
  return {};
}

Outcome Operations::MoveToTrash(const std::string &path) {
  return Trash(path, true);
}

Outcome Operations::Trash(const std::string &path, bool undoable) {
  const std::string name = BaseName(path);
  if (IsProtected(places_, path) || ShowsTrash(places_, path)) {
    return Failed(Reason::kMoveToTrash, name, EPERM);
  }
  const auto described = files_->Describe(path);
  if (!described) {
    return Failed(Reason::kMoveToTrash, name, described.error());
  }
  if (const auto made = MakeTrashFolders(); !made) {
    return Failed(Reason::kMoveToTrash, name, made.error());
  }
  const std::string items = TrashItems(places_);
  const std::string trash_name =
      TrashName(name, described->entry.kind == Kind::kFolder,
                [this, &items](const std::string &candidate) {
                  return files_->Exists(Join(items, candidate)) ||
                         records_->Exists(candidate);
                });
  if (const auto put = PutInTrash(path, trash_name); !put) {
    return Failed(Reason::kMoveToTrash, name, put.error());
  }
  if (undoable) {
    undo_->Keep("Move to Trash",
                [this, step = Trashed{.trash_name = trash_name,
                                      .identity = described->identity}] {
                  return Reverse(step);
                });
  }
  Outcome outcome;
  outcome.changed = {Parent(path), items};
  if (described->entry.kind == Kind::kFolder) {
    outcome.trashed_folder = path;
  }
  return outcome;
}

std::expected<void, int> Operations::PutInTrash(const std::string &path,
                                                const std::string &trash_name) {
  // A path that isn't UTF-8 gets no record, so it can't be put back.
  const bool recorded = IsUtf8(path);
  if (recorded) {
    if (const auto written = records_->Write(trash_name, path, clock_->Utc());
        !written) {
      return written;
    }
  }
  const auto moved = files_->Move(path, Join(TrashItems(places_), trash_name));
  if (!moved && recorded) {
    [[maybe_unused]] const auto dropped = records_->Remove(trash_name);
  }
  return moved;
}

Outcome Operations::PutBack(const std::string &name) {
  const auto origin = records_->Origin(name);
  if (!origin || !ValidOrigin(places_, *origin)) {
    return Failed(Reason::kPutBack, name, ENOENT);
  }
  const std::string folder = Parent(*origin);
  const std::string restored = BaseName(*origin);
  const auto parent = files_->Describe(folder);
  if (!parent || parent->entry.kind != Kind::kFolder) {
    return Failed(Reason::kPutBackNoFolder, restored, 0);
  }
  const std::string items = TrashItems(places_);
  if (const auto moved = files_->Move(Join(items, name), *origin); !moved) {
    return moved.error() == EEXIST
               ? Failed(Reason::kPutBackTaken, restored, 0)
               : Failed(Reason::kPutBack, name, moved.error());
  }
  [[maybe_unused]] const auto dropped = records_->Remove(name);
  Outcome outcome;
  outcome.changed = {folder, items};
  outcome.select = restored;
  return outcome;
}

Outcome Operations::EmptyTrash() {
  const std::string items = TrashItems(places_);
  Outcome outcome;
  outcome.changed = {items};
  const auto names =
      files_->Names(items, std::numeric_limits<std::size_t>::max());
  if (!names) {
    // A Trash that was never made holds nothing to delete.
    if (names.error() != ENOENT) {
      outcome.failure = Failure{
          .reason = Reason::kEmptyTrash, .name = {}, .error = 0, .count = 1};
    }
    return outcome;
  }
  std::size_t failed = 0;
  for (const std::string &name : *names) {
    if (files_->RemoveTree(Join(items, name))) {
      [[maybe_unused]] const auto dropped = records_->Remove(name);
    } else {
      ++failed;
    }
  }
  if (failed > 0) {
    outcome.failure = Failure{
        .reason = Reason::kEmptyTrash, .name = {}, .error = 0, .count = failed};
  }
  return outcome;
}

std::optional<std::size_t> Operations::TrashCount() {
  const auto names = files_->Names(TrashItems(places_), kMostEntries);
  if (!names) {
    return std::nullopt;
  }
  return names->size();
}

bool Operations::TrashHolds() {
  const auto names = files_->Names(TrashItems(places_), 1);
  return names && !names->empty();
}

bool Operations::CanPutBack(const std::string &name) {
  const auto origin = records_->Origin(name);
  return origin && ValidOrigin(places_, *origin);
}

}  // namespace solibre::fileoperations
