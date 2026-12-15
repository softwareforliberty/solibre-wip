#include "operations.h"

#include <array>
#include <cerrno>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "browse/core/files_ports.h"
#include "browse/core/listing.h"
#include "browse/core/places.h"
#include "entry_names.h"
#include "failure.h"
#include "path_text.h"
#include "system_ports.h"

namespace solibre::files {

namespace {

// The name New Folder starts from (R3).
constexpr std::string_view kNewFolderName = "untitled folder";

}  // namespace

Operations::Operations(FileSystem &files, TrashRecords &records, Clock &clock,
                       Places places)
    : files_(&files),
      records_(&records),
      clock_(&clock),
      places_(std::move(places)) {}

Outcome Operations::Failed(Reason reason, const std::string &name, int error,
                           std::vector<std::string> changed) {
  Outcome outcome;
  outcome.changed = std::move(changed);
  outcome.failure =
      Failure{.reason = reason, .name = DisplayName(name), .error = error};
  return outcome;
}

std::optional<Described> Operations::Find(const std::string &path,
                                          const Identity &identity) {
  auto described = files_->Describe(path);
  if (!described || !(described->identity == identity)) {
    return std::nullopt;
  }
  return *described;
}

Outcome Operations::NewFolder(const std::string &folder) {
  const std::string name =
      NumberedName(std::string(kNewFolderName), true, "", kMostNameBytes,
                   [this, &folder](const std::string &candidate) {
                     return files_->Exists(Join(folder, candidate));
                   });
  const std::string path = Join(folder, name);
  const auto made = files_->MakeFolder(path, Privacy::kShared);
  if (!made) {
    return Failed(Reason::kMakeFolder, name, made.error());
  }
  if (const auto described = files_->Describe(path)) {
    step_ = MadeFolder{.path = path, .identity = described->identity};
  } else {
    // The earlier operation's undo no longer follows the last operation.
    step_.reset();
  }
  Outcome outcome;
  outcome.changed = {folder};
  outcome.select = name;
  return outcome;
}

std::optional<NameRule> Operations::CheckName(const std::string &folder,
                                              const std::string &old_name,
                                              const std::string &new_name) {
  if (new_name == old_name) {
    return std::nullopt;
  }
  if (const auto rule = ShapeRule(new_name)) {
    return rule;
  }
  if (files_->Exists(Join(folder, new_name))) {
    return NameRule::kTaken;
  }
  return std::nullopt;
}

Outcome Operations::Rename(const std::string &folder,
                           const std::string &old_name,
                           const std::string &new_name) {
  if (new_name == old_name) {
    return {};
  }
  if (ShapeRule(new_name)) {
    return Failed(Reason::kRename, old_name, EINVAL);
  }
  const std::string from = Join(folder, old_name);
  const std::string to = Join(folder, new_name);
  const auto described = files_->Describe(from);
  if (!described) {
    return Failed(Reason::kRename, old_name, described.error());
  }
  const auto moved = files_->Move(from, to);
  if (!moved) {
    return Failed(Reason::kRename, old_name, moved.error());
  }
  step_ = Renamed{.folder = folder,
                  .old_name = old_name,
                  .new_name = new_name,
                  .identity = described->identity};
  Outcome outcome;
  outcome.changed = {folder};
  outcome.select = new_name;
  if (described->entry.kind == Kind::kFolder) {
    outcome.renamed = FolderMove{.from = from, .to = to};
  }
  return outcome;
}

Outcome Operations::Undo() {
  const std::optional<UndoStep> step = std::exchange(step_, std::nullopt);
  if (!step) {
    return {};
  }
  return std::visit([this](const auto &each) { return Reverse(each); }, *step);
}

Outcome Operations::Reverse(const MadeFolder &step) {
  const std::string name = BaseName(step.path);
  if (!Find(step.path, step.identity) ||
      !files_->RemoveEmptyFolder(step.path)) {
    return Failed(Reason::kUndoChanged, name, 0, {Parent(step.path)});
  }
  Outcome outcome;
  outcome.changed = {Parent(step.path)};
  return outcome;
}

Outcome Operations::Reverse(const Renamed &step) {
  const std::string from = Join(step.folder, step.new_name);
  const std::string to = Join(step.folder, step.old_name);
  const auto found = Find(from, step.identity);
  if (!found || files_->Exists(to) || !files_->Move(from, to)) {
    return Failed(Reason::kUndoChanged, step.new_name, 0, {step.folder});
  }
  Outcome outcome;
  outcome.changed = {step.folder};
  outcome.select = step.old_name;
  if (found->entry.kind == Kind::kFolder) {
    outcome.renamed = FolderMove{.from = from, .to = to};
  }
  return outcome;
}

Outcome Operations::Reverse(const Trashed &step) {
  if (!Find(Join(TrashItems(places_), step.trash_name), step.identity)) {
    return Failed(Reason::kUndoChanged, step.trash_name, 0,
                  {TrashItems(places_)});
  }
  return PutBack(step.trash_name);
}

Outcome Operations::Reverse(const Duplicated &step) {
  if (!Find(step.path, step.identity)) {
    return Failed(Reason::kUndoChanged, BaseName(step.path), 0,
                  {Parent(step.path), TrashItems(places_)});
  }
  return Trash(step.path, false);
}

std::string Operations::UndoTitle() const {
  if (!step_) {
    return "Undo";
  }
  static constexpr std::array<std::string_view, std::variant_size_v<UndoStep>>
      kOperations{"New Folder", "Rename", "Move to Trash", "Duplicate"};
  return "Undo " + std::string(kOperations.at(step_->index()));
}

}  // namespace solibre::files
