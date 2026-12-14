#include "load.h"

#include <kdl.h>

#include <optional>
#include <string>
#include <utility>
#include <variant>

#include "core/schema.h"
#include "core/types.h"
#include "document.h"
#include "file/fixup.h"
#include "file/migrate.h"
#include "messages.h"
#include "ports.h"

namespace solibre::config {

namespace {

// The keys of `found` that are invalid or missing, at their defaults, for R33's
// check of a migration's result.
WrittenKeys DefaultsOf(const SchemaTree &tree, const EffectiveResult &found) {
  WrittenKeys defaults;
  for (const auto *paths : {&found.invalid, &found.missing}) {
    for (const std::string &path : *paths) {
      const KeyId id = KeyIndex(tree, path);
      defaults[id] = tree.Key(id).default_value;
    }
  }
  return defaults;
}

}  // namespace

kdl::Document Loader::BuildMissing(const Address &address,
                                   const SchemaTree &tree) {
  kdl::Document defaults = DefaultDocument(tree);
  const std::optional<Source> source = files_.FindSource(address);
  if (!source.has_value()) {
    return defaults;
  }
  if (!source->text.has_value()) {
    log_.Line(messages::CannotMigrate(
        layout_, address, source->version,
        messages::ErrorText(source->text.error().error)));
    return defaults;
  }
  auto checked = CheckFile(*source->text, source->version);
  if (!checked.has_value()) {
    log_.Line(messages::CannotMigrate(layout_, address, source->version,
                                      checked.error().message));
    return defaults;
  }
  MigrateResult migrated = Migrate(std::move(*checked), tree, source->version);
  if (migrated.no_step) {
    log_.Line(messages::NoMigration(layout_, address, source->version));
    return defaults;
  }
  log_.Line(messages::Migrated(layout_, address, source->version));
  for (const MigrationFailure &failure : migrated.failures) {
    log_.Line(messages::MigrationFailed(layout_, address, source->version,
                                        failure.operation, failure.path));
  }
  // R33: a missing key takes its default, and an invalid value is replaced by
  // its default.
  const EffectiveResult found = Effective(ConfigNode(migrated.document), tree);
  ApplyWrites(migrated.document, tree, DefaultsOf(tree, found), false);
  return std::move(migrated.document);
}

LoadOutcome Loader::Check(const Address &address, const SchemaTree &tree,
                          const FileText &read) {
  LoadOutcome outcome;
  auto checked = CheckFile(read.text, address.version);
  if (checked.has_value()) {
    outcome.kind = LoadOutcome::Kind::kRead;
    outcome.document = std::move(*checked);
    outcome.stamp = read.stamp;
    return outcome;
  }
  // R27: moved aside, and rebuilt from the defaults. A move that fails leaves
  // the file, which nothing may then be written over.
  const auto moved = files_.MoveAside(address);
  if (!moved.has_value()) {
    outcome.kind = LoadOutcome::Kind::kReadFailed;
    outcome.error = moved.error().error;
    return outcome;
  }
  log_.Line(
      messages::Broken(layout_, address, checked.error().message, *moved));
  outcome.kind = LoadOutcome::Kind::kBuilt;
  outcome.document = DefaultDocument(tree);
  return outcome;
}

LoadOutcome Loader::Load(const Address &address, const SchemaTree &tree,
                         const std::optional<Stamp> &last) {
  LoadOutcome outcome;
  const auto prepared = files_.Prepare(address);
  if (!prepared.has_value()) {
    outcome.kind = LoadOutcome::Kind::kUnreachable;
    outcome.error = prepared.error().error;
    return outcome;
  }
  if (std::holds_alternative<MovedAside>(*prepared)) {
    // R24, R28: rebuilt from the defaults, never migrated.
    outcome.kind = LoadOutcome::Kind::kBuilt;
    outcome.document = DefaultDocument(tree);
    return outcome;
  }
  if (std::holds_alternative<Missing>(*prepared)) {
    outcome.kind = LoadOutcome::Kind::kBuilt;
    outcome.document = BuildMissing(address, tree);
    return outcome;
  }
  if (last.has_value() && *last == std::get<Stamp>(*prepared)) {
    return outcome;
  }
  auto read = files_.Read(address);
  if (!read.has_value()) {
    outcome.kind = LoadOutcome::Kind::kReadFailed;
    outcome.error = read.error().error;
    return outcome;
  }
  return Check(address, tree, *read);
}

}  // namespace solibre::config
