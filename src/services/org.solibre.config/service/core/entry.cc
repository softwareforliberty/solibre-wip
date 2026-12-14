#include "entry.h"

#include <kdl.h>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstddef>
#include <expected>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/backoff.h"
#include "core/schema.h"
#include "core/types.h"
#include "core/values.h"
#include "document.h"
#include "file/fixup.h"
#include "load.h"
#include "messages.h"
#include "ports.h"

namespace solibre::config {

namespace {

constexpr double kMsPerSecond = 1000;

int Seconds(double ms) {
  return static_cast<int>(std::lround(ms / kMsPerSecond));
}

// Whether a load of this cause reads the file whatever its stamp: an open and
// a read retry do, the others only a new one.
bool ReadsAnyStamp(LoadCause cause) {
  return cause == LoadCause::kFirst || cause == LoadCause::kOpen ||
         cause == LoadCause::kReadRetry;
}

// Whether the cause is one whose scope root gone is worded as a failed write
// (R40).
bool IsWriteCause(LoadCause cause) {
  return cause == LoadCause::kFirst || cause == LoadCause::kOpen ||
         cause == LoadCause::kWrite;
}

// The keys of a write with each key id once, at its first place and with its
// last value (R37): a path named again changes the key again, and a reply
// holds the key at most once.
std::vector<const PathValue *> LastOfEach(const SchemaTree &tree,
                                          const std::vector<PathValue> &keys) {
  std::vector<const PathValue *> last;
  std::map<KeyId, std::size_t> place;
  for (const PathValue &key : keys) {
    const auto [found, added] =
        place.emplace(KeyIndex(tree, key.path), last.size());
    if (added) {
      last.push_back(&key);
    } else {
      last[found->second] = &key;
    }
  }
  return last;
}

}  // namespace

void Entry::SetSchemaAfresh(SchemaTree tree) {
  tree_ = std::move(tree);
  values_ = Defaults(tree_);
  doc_ = kdl::Document{};
  stamp_.reset();
  written_.clear();
}

void Entry::AddSharer(ClientRef client) { sharers_.insert(client); }

void Entry::AddConflicted(ClientRef client, SchemaTree tree) {
  conflicted_.emplace(client, std::move(tree));
}

void Entry::Remove(ClientRef client) {
  sharers_.erase(client);
  conflicted_.erase(client);
}

const SchemaTree &Entry::TreeOf(ClientRef client) const {
  const auto found = conflicted_.find(client);
  return found == conflicted_.end() ? tree_ : found->second;
}

void Entry::MarkUnwritten(double now) {
  if (!unwritten_) {
    unwritten_ = true;
    write_due_ = now + kWriteDelayMs;
  }
}

void Entry::Publish(const Values &before, std::vector<Notice> &notices) const {
  const std::vector<KeyId> changed = Diff(before, values_);
  if (changed.empty()) {
    return;
  }
  for (const ClientRef &client : sharers_) {
    Notice notice{.to = client, .changed = {}};
    for (const KeyId id : changed) {
      notice.changed.push_back(
          PathValue{.path = tree_.Key(id).path, .value = values_[id]});
    }
    notices.push_back(std::move(notice));
  }
}

void Entry::StartFromDefaults() {
  doc_ = DefaultDocument(tree_);
  values_ = Defaults(tree_);
}

void Entry::ScheduleRetry(Ports &ports, LoadCause cause, int error,
                          double now) {
  // A retry already waiting isn't scheduled or logged again.
  const EntryState failed = state_;
  const bool waiting = failed != EntryState::kCurrent && retry_due_ > now;
  if (waiting) {
    return;
  }
  Backoff &backoff =
      failed == EntryState::kReadFailing ? read_backoff_ : write_backoff_;
  const double wait = backoff.Next();
  retry_due_ = now + wait;
  ports.log.Line(
      IsWriteCause(cause) && failed == EntryState::kUnreachable
          ? messages::CannotWrite(ports.layout, address_, error, Seconds(wait))
          : messages::CannotRead(ports.layout, address_, error, Seconds(wait)));
}

void Entry::NoteFailure(Ports &ports, EntryState failed, LoadCause cause,
                        int error, double now) {
  if (state_ != failed) {
    state_ = failed;
    retry_due_ = now;
  }
  ScheduleRetry(ports, cause, error, now);
  // An entry with no values yet serves the defaults.
  if (cause == LoadCause::kFirst) {
    StartFromDefaults();
  }
}

void Entry::AdoptDocument(Ports &ports, LoadOutcome &loaded, double now,
                          std::vector<Notice> &notices) {
  const Values before = values_;
  // R31: the keys clients wrote since the last read take their values.
  Rebase(loaded.document, tree_, written_);
  doc_ = std::move(loaded.document);
  const EffectiveResult found = Effective(ConfigNode(doc_), tree_);
  for (const std::string &path : found.invalid) {
    ports.log.Line(messages::InvalidValue(ports.layout, address_, path));
  }
  // R25: the keys the file lacks are added with their defaults.
  const bool added = ApplyWrites(doc_, tree_, {}, true);
  values_ = found.values;
  if (added || !written_.empty() || loaded.kind == LoadOutcome::Kind::kBuilt) {
    MarkUnwritten(now);
  }
  Publish(before, notices);
}

bool Entry::SettleLoad(Ports &ports, const LoadOutcome &loaded, LoadCause cause,
                       double now) {
  using Kind = LoadOutcome::Kind;
  switch (loaded.kind) {
    case Kind::kUnreachable:
      // R40: the values held are served, and the walk is tried again.
      NoteFailure(ports, EntryState::kUnreachable, cause, loaded.error, now);
      return false;
    case Kind::kReadFailed:
      // R41: the file exists and can't be read. Nothing is written over it.
      NoteFailure(ports, EntryState::kReadFailing, cause, loaded.error, now);
      break;
    case Kind::kUnchanged:
      state_ = EntryState::kCurrent;
      break;
    case Kind::kRead:
      state_ = EntryState::kCurrent;
      stamp_ = loaded.stamp;
      break;
    case Kind::kBuilt:
      state_ = EntryState::kCurrent;
      stamp_.reset();
      break;
  }
  return true;
}

bool Entry::Load(Ports &ports, LoadCause cause, double now,
                 std::vector<Notice> &notices) {
  using Kind = LoadOutcome::Kind;
  LoadOutcome loaded = ports.loader.Load(
      address_, tree_, ReadsAnyStamp(cause) ? std::nullopt : stamp_);
  if (!SettleLoad(ports, loaded, cause, now)) {
    return false;
  }
  if (state_ == EntryState::kCurrent) {
    write_backoff_.Reset();
    read_backoff_.Reset();
  }
  if (loaded.kind == Kind::kRead || loaded.kind == Kind::kBuilt) {
    AdoptDocument(ports, loaded, now, notices);
  }
  // The walk may have made the folders again (R30).
  if (HasClients() || cause == LoadCause::kFirst) {
    ports.watches.Watch(address_);
  }
  return loaded.kind == Kind::kBuilt;
}

std::expected<WriteResult, WriteProblem> Entry::Write(
    ClientRef from, CapClass writer_class, const std::vector<PathValue> &keys,
    double now) {
  const SchemaTree &tree = TreeOf(from);
  // R39, R45: a path the client's own schema lacks ends its connection.
  const bool unknown = std::ranges::any_of(keys, [&tree](const PathValue &key) {
    return KeyIndex(tree, key.path) == kNoKey;
  });
  if (unknown) {
    return std::unexpected(WriteProblem::kUnknownKey);
  }
  WriteResult result{};
  if (IsConflicted(from)) {
    // R38: acknowledged, and neither stored nor sent on.
    return result;
  }
  Values candidate = values_;
  WrittenKeys applied;
  for (const PathValue *key : LastOfEach(tree, keys)) {
    const KeyId id = KeyIndex(tree, key->path);
    if (IsValid(tree.Key(id), key->value)) {
      candidate[id] = key->value;
      applied[id] = key->value;
    } else {
      result.rejected.push_back(
          PathValue{.path = key->path, .value = values_[id]});
    }
  }
  if (EncodedSize(candidate) > kValuesLimit) {
    return std::unexpected(WriteProblem::kValuesTooLarge);
  }
  const Values before = values_;
  ApplyWrites(doc_, tree_, applied, false);
  for (const auto &[id, value] : applied) {
    written_[id] = value;
  }
  values_ = std::move(candidate);
  if (!applied.empty()) {
    MarkUnwritten(now);
    last_class_ = writer_class;
  }
  // R37: every other client gets one change event for the write.
  std::vector<Notice> all;
  Publish(before, all);
  std::ranges::copy_if(
      all, std::back_inserter(result.notices),
      [from](const Notice &notice) { return notice.to != from; });
  return result;
}

void Entry::WriteNow(Ports &ports, double now, std::vector<Notice> &notices) {
  const std::optional<std::string> text = PrepareWrite(ports, now, notices);
  if (text.has_value()) {
    FinishWrite(ports, now, ports.files.Write(address_, *text));
  }
}

std::optional<std::string> Entry::PrepareWrite(Ports &ports, double now,
                                               std::vector<Notice> &notices) {
  // R41: nothing is written over a file that couldn't be read.
  if (!unwritten_ || state_ == EntryState::kReadFailing) {
    return std::nullopt;
  }
  // R31: a file that isn't as it was read or written is loaded first, so the
  // service never writes over a change it hasn't seen. An unreachable entry
  // loads first too, since the walk is what it lacks.
  if (state_ == EntryState::kUnreachable ||
      ports.files.StampOf(address_) != stamp_) {
    static_cast<void>(Load(ports, LoadCause::kWrite, now, notices));
    if (state_ != EntryState::kCurrent || !unwritten_) {
      return std::nullopt;
    }
  }
  auto rendered = Render(doc_, address_.app, address_.name);
  if (!rendered.has_value()) {
    FinishWrite(ports, now, std::unexpected(FileFailure{.error = EINVAL}));
    return std::nullopt;
  }
  return std::move(*rendered);
}

void Entry::FinishWrite(Ports &ports, double now,
                        const std::expected<Stamp, FileFailure> &written) {
  if (!written.has_value()) {
    last_write_failed_ = true;
    const double wait = write_backoff_.Next();
    write_due_ = now + wait;
    ports.log.Line(messages::CannotWrite(ports.layout, address_,
                                         written.error().error, Seconds(wait)));
    return;
  }
  stamp_ = *written;
  unwritten_ = false;
  last_write_failed_ = false;
  written_.clear();
  write_backoff_.Reset();
}

void Entry::FileEvent(double now) {
  if (state_ == EntryState::kCurrent) {
    // The read waits for the file to be quiet, so an editor that truncates and
    // then writes is read whole; it waits no longer than the cap, so R30's
    // second still holds.
    if (!reload_due_.has_value()) {
      reload_first_ = now;
    }
    reload_due_ = std::min(now + kSettleMs, reload_first_ + kSettleCapMs);
  } else {
    retry_due_ = std::min(retry_due_, now + kSettleMs);
  }
}

std::optional<double> Entry::Due() const {
  std::optional<double> due;
  const auto consider = [&due](double at) {
    due = due.has_value() ? std::min(*due, at) : at;
  };
  if (state_ == EntryState::kCurrent) {
    if (unwritten_) {
      consider(write_due_);
    }
    if (reload_due_.has_value()) {
      consider(*reload_due_);
    }
  } else {
    consider(retry_due_);
  }
  return due;
}

void Entry::ActOnRetry(Ports &ports, double now, std::vector<Notice> &notices) {
  // A retry: a write when changes are unwritten (which loads first), else a
  // read (R40, R41).
  if ((state_ == EntryState::kUnreachable && unwritten_) ||
      Load(ports, LoadCause::kReadRetry, now, notices)) {
    WriteNow(ports, now, notices);
  }
}

void Entry::ActOnReload(Ports &ports, double now,
                        std::vector<Notice> &notices) {
  reload_due_.reset();
  // The service's own write leaves the stamp it took, so it costs no walk.
  const bool own =
      stamp_.has_value() && ports.files.StampOf(address_) == stamp_;
  if (!own && Load(ports, LoadCause::kFileEvent, now, notices)) {
    WriteNow(ports, now, notices);
  }
}

void Entry::Act(Ports &ports, double now, std::vector<Notice> &notices) {
  if (state_ != EntryState::kCurrent && retry_due_ <= now) {
    ActOnRetry(ports, now, notices);
  }
  if (state_ != EntryState::kCurrent) {
    return;
  }
  if (reload_due_.has_value() && *reload_due_ <= now) {
    ActOnReload(ports, now, notices);
  }
  if (state_ == EntryState::kCurrent && unwritten_ && write_due_ <= now) {
    WriteNow(ports, now, notices);
  }
}

}  // namespace solibre::config
