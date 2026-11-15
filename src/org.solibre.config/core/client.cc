#include "client.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "backoff.h"
#include "protocol.h"
#include "schema.h"
#include "types.h"
#include "values.h"

namespace solibre::config {

namespace {

// The most a config's values take on the wire (R8, Limits).
constexpr std::size_t kValuesLimit = std::size_t{32} * 1024;

// The one protocol version the library speaks (R44).
constexpr std::uint16_t kProtocolVersion = 1;

WireScope WireScopeOf(Scope scope) {
  return scope == Scope::kMachine ? WireScope::kMachine : WireScope::kEdition;
}

// What R18's line and Open's error call a refusal.
const char *RefusalName(WireRefusal refusal) {
  switch (refusal) {
    case WireRefusal::kUnsupportedVersion:
      return "unsupported-version";
    case WireRefusal::kInvalidName:
      return "invalid-name";
    case WireRefusal::kInvalidSchema:
      return "invalid-schema";
    case WireRefusal::kNotPermitted:
      return "not-permitted";
    case WireRefusal::kLimit:
      break;
  }
  return "limit";
}

// The refusal Open can fail with; `unsupported-version` is R18's alone.
std::optional<Refusal> NamedRefusal(WireRefusal refusal) {
  switch (refusal) {
    case WireRefusal::kInvalidName:
      return Refusal::kInvalidName;
    case WireRefusal::kInvalidSchema:
      return Refusal::kInvalidSchema;
    case WireRefusal::kNotPermitted:
      return Refusal::kNotPermitted;
    case WireRefusal::kLimit:
      return Refusal::kLimit;
    case WireRefusal::kUnsupportedVersion:
      break;
  }
  return std::nullopt;
}

// Whether a scalar is of the base's type, whatever its constraints.
bool ScalarHasBase(Base base, const Scalar &scalar) {
  switch (base) {
    case Base::kBool:
      return std::holds_alternative<bool>(scalar);
    case Base::kInt:
      return std::holds_alternative<std::int64_t>(scalar);
    case Base::kDouble:
      return std::holds_alternative<double>(scalar);
    case Base::kString:
    case Base::kEnum:
      return std::holds_alternative<std::string>(scalar);
    case Base::kColour:
      return std::holds_alternative<Colour>(scalar);
  }
  return false;
}

// Whether a value is of the kind's type, whatever its constraints.
bool HasKind(const Kind &kind, const Value &value) {
  if (const auto *list = std::get_if<std::vector<Scalar>>(&value.data)) {
    return kind.list && std::ranges::all_of(*list, [&kind](const Scalar &item) {
             return ScalarHasBase(kind.base, item);
           });
  }
  if (kind.list) {
    return false;
  }
  return std::visit(
      [&kind](const auto &held) {
        using Held = std::decay_t<decltype(held)>;
        if constexpr (std::is_same_v<Held, std::vector<Scalar>>) {
          return false;
        } else {
          return ScalarHasBase(kind.base, Scalar(held));
        }
      },
      value.data);
}

// A value the server sent for a key, which must be of the key's kind. One that
// fails the key's other checks is the key's default (R16).
std::optional<Value> Served(const KeySpec &spec, const Value &value) {
  if (!HasKind(spec.kind, value)) {
    return std::nullopt;
  }
  return IsValid(spec, value) ? value : spec.default_value;
}

}  // namespace

ClientSession::ClientSession(SchemaTree tree, SessionOptions options)
    : tree_(std::move(tree)),
      options_(std::move(options)),
      server_(Defaults(tree_)),
      current_(server_) {}

std::vector<std::string> ClientSession::PathsOf(std::vector<KeyId> keys) const {
  std::ranges::sort(keys);
  std::vector<std::string> paths;
  paths.reserve(keys.size());
  for (const KeyId key : keys) {
    paths.push_back(tree_.Key(key).path);
  }
  return paths;
}

void ClientSession::Recompute() {
  current_ = server_;
  for (const auto &[key, pending] : pending_) {
    current_[key] = pending.value;
  }
}

void ClientSession::Emit(const Values &before) {
  const std::vector<KeyId> changed = Diff(before, current_);
  if (!changed.empty()) {
    changes_.push_back(
        ChangeEvent{.paths = PathsOf(changed), .values = server_});
  }
}

void ClientSession::Connected(double /*now_ms*/) {
  connected_ = true;
  open_ready_ = false;
  reconnect_at_.reset();
  awaiting_.clear();
  sends_.emplace_back(Hello{.lowest = kProtocolVersion,
                            .highest = kProtocolVersion,
                            .app = options_.app});
  awaiting_.push_back(Await{.kind = Awaiting::kHello, .write = 0, .keys = {}});
}

void ClientSession::Lost(double now_ms) {
  connected_ = false;
  open_ready_ = false;
  awaiting_.clear();
  sends_.clear();
  send_due_.reset();
  // What was in flight is sent again, merged, once reconnected (R17).
  for (auto &[key, pending] : pending_) {
    if (pending.state == PendingState::kSent) {
      pending.state = PendingState::kMerged;
    }
  }
  if (!stopped_) {
    reconnect_at_ = now_ms + backoff_.Next();
  }
}

std::vector<std::string> ClientSession::Edit(std::span<const KeyChange> changes,
                                             double now_ms) {
  std::vector<const KeyChange *> applied;
  std::vector<KeyId> kept;
  for (const KeyChange &change : changes) {
    if (change.value == current_[change.key]) {
      continue;
    }
    if (IsValid(tree_.Key(change.key), change.value)) {
      applied.push_back(&change);
    } else {
      kept.push_back(change.key);
    }
  }
  Values candidate = current_;
  for (const KeyChange *change : applied) {
    candidate[change->key] = change->value;
  }
  if (EncodedSize(candidate) > kValuesLimit) {
    // R8: none of the keys applies, and all of them are returned.
    for (const KeyChange *change : applied) {
      kept.push_back(change->key);
    }
    return PathsOf(std::move(kept));
  }
  for (const KeyChange *change : applied) {
    pending_[change->key] =
        Pending{.value = change->value,
                .state = options_.autosave ? PendingState::kMerged
                                           : PendingState::kUnsaved,
                .write = 0};
  }
  Recompute();
  if (options_.autosave && !applied.empty()) {
    ScheduleSend(now_ms);
  }
  return PathsOf(std::move(kept));
}

void ClientSession::ScheduleSend(double now_ms) {
  if (!CanSend()) {
    return;
  }
  const double due =
      last_write_ms_.has_value() ? *last_write_ms_ + kMergeMs : now_ms;
  if (now_ms >= due) {
    SendMerged(now_ms);
  } else {
    send_due_ = due;
  }
}

void ClientSession::SendMerged(double now_ms) {
  send_due_.reset();
  if (!CanSend()) {
    return;
  }
  Write write{.handle = handle_, .keys = {}};
  Await await{.kind = Awaiting::kWrite, .write = next_write_, .keys = {}};
  for (auto &[key, pending] : pending_) {
    if (pending.state == PendingState::kMerged) {
      write.keys.push_back({tree_.Key(key).path, pending.value});
      await.keys.emplace_back(key, pending.value);
      pending.state = PendingState::kSent;
      pending.write = next_write_;
    }
  }
  if (write.keys.empty()) {
    return;
  }
  ++next_write_;
  last_write_ms_ = now_ms;
  sends_.emplace_back(std::move(write));
  awaiting_.push_back(std::move(await));
}

void ClientSession::Save(double now_ms) {
  for (auto &[key, pending] : pending_) {
    if (pending.state == PendingState::kUnsaved) {
      pending.state = PendingState::kMerged;
    }
  }
  SendMerged(now_ms);
}

void ClientSession::Closing(double now_ms) {
  SendMerged(now_ms);
  if (CanSend()) {
    sends_.emplace_back(Close{.handle = handle_});
  }
}

void ClientSession::Tick(double now_ms) {
  if (send_due_.has_value() && now_ms >= *send_due_) {
    SendMerged(now_ms);
  }
}

std::vector<ClientMessage> ClientSession::TakeSends() {
  return std::exchange(sends_, {});
}

std::vector<ChangeEvent> ClientSession::TakeChanges() {
  return std::exchange(changes_, {});
}

Values ClientSession::Overlay(const ChangeEvent &event) const {
  Values values = event.values;
  for (const auto &[key, pending] : pending_) {
    values[key] = pending.value;
  }
  return values;
}

std::optional<double> ClientSession::Due() const {
  std::optional<double> due = send_due_;
  if (!connected_ && !stopped_ && reconnect_at_.has_value() &&
      (!due.has_value() || *reconnect_at_ < *due)) {
    due = reconnect_at_;
  }
  return due;
}

bool ClientSession::WantsConnect(double now_ms) const {
  return !connected_ && !stopped_ && reconnect_at_.has_value() &&
         now_ms >= *reconnect_at_;
}

bool ClientSession::Synced() const {
  const bool merged = std::ranges::any_of(pending_, [](const auto &entry) {
    return entry.second.state == PendingState::kMerged;
  });
  return CanSend() && !stopped_ && awaiting_.empty() && !merged;
}

std::optional<std::string> ClientSession::TakeStopLine() {
  return std::exchange(stop_line_, std::nullopt);
}

void ClientSession::Stop(WireRefusal refusal) {
  stopped_ = true;
  connected_ = false;
  open_ready_ = false;
  reconnect_at_.reset();
  send_due_.reset();
  sends_.clear();
  awaiting_.clear();
  if (outcome_.state == OpenState::kWaiting) {
    outcome_.state = OpenState::kReady;
  }
  stop_line_ = "config: " + options_.app + " " + options_.name +
               ": refused: " + RefusalName(refusal);
}

void ClientSession::OnRefused(WireRefusal refusal) {
  const std::optional<Await> answered =
      awaiting_.empty() ? std::nullopt
                        : std::optional<Await>(std::move(awaiting_.front()));
  if (answered.has_value()) {
    awaiting_.pop_front();
  }
  const bool opening =
      !answered.has_value() || answered->kind != Awaiting::kWrite;
  const std::optional<Refusal> named = NamedRefusal(refusal);
  if (opening && !open_returned_ && named.has_value()) {
    outcome_.state = OpenState::kFailed;
    outcome_.error =
        Error{*named, std::string("refused: ") + RefusalName(refusal)};
    connected_ = false;
    return;
  }
  Stop(refusal);
}

bool ClientSession::OnOpened(const Opened &opened, double now_ms) {
  if (opened.values.size() != tree_.KeyCount()) {
    return false;
  }
  Values served;
  for (KeyId key = 0; key < opened.values.size(); ++key) {
    std::optional<Value> value = Served(tree_.Key(key), opened.values[key]);
    if (!value.has_value()) {
      return false;
    }
    served.push_back(std::move(*value));
  }
  if (!awaiting_.empty()) {
    awaiting_.pop_front();
  }
  const Values before = current_;
  server_ = std::move(served);
  handle_ = opened.handle;
  open_ready_ = true;
  backoff_.Reset();
  Recompute();
  Emit(before);
  if (outcome_.state == OpenState::kWaiting) {
    outcome_.state = OpenState::kReady;
  }
  // What the server hasn't acknowledged goes on, merged (R17).
  ScheduleSend(now_ms);
  return true;
}

bool ClientSession::OnWritten(const Written &written) {
  std::vector<std::pair<KeyId, Value>> rejected;
  for (const KeyValue &entry : written.rejected) {
    const KeyId key = KeyIndex(tree_, entry.path);
    if (key == kNoKey) {
      return false;
    }
    std::optional<Value> value = Served(tree_.Key(key), entry.value);
    if (!value.has_value()) {
      return false;
    }
    rejected.emplace_back(key, std::move(*value));
  }
  if (awaiting_.empty() || awaiting_.front().kind != Awaiting::kWrite) {
    return true;
  }
  const Await await = std::move(awaiting_.front());
  awaiting_.pop_front();
  const Values before = current_;
  for (const auto &[key, value] : await.keys) {
    const auto held =
        std::ranges::find(rejected, key, &std::pair<KeyId, Value>::first);
    // The server holds this write's value, or for a rejected key its own.
    server_[key] = held != rejected.end() ? held->second : value;
    const auto pending = pending_.find(key);
    if (pending != pending_.end() &&
        pending->second.state == PendingState::kSent &&
        pending->second.write == await.write) {
      pending_.erase(pending);
    }
  }
  Recompute();
  Emit(before);
  return true;
}

bool ClientSession::OnChanged(const Changed &changed) {
  std::vector<std::pair<KeyId, Value>> held;
  for (const KeyValue &entry : changed.changed) {
    const KeyId key = KeyIndex(tree_, entry.path);
    if (key == kNoKey) {
      return false;
    }
    std::optional<Value> value = Served(tree_.Key(key), entry.value);
    if (!value.has_value()) {
      return false;
    }
    held.emplace_back(key, std::move(*value));
  }
  const Values before = current_;
  for (auto &[key, value] : held) {
    server_[key] = std::move(value);
  }
  Recompute();
  Emit(before);
  return true;
}

bool ClientSession::Received(const ServerMessage &message, double now_ms) {
  if (stopped_) {
    return true;
  }
  return std::visit(
      [this, now_ms](const auto &held) {
        using Held = std::decay_t<decltype(held)>;
        if constexpr (std::is_same_v<Held, Welcome>) {
          if (!awaiting_.empty()) {
            awaiting_.pop_front();
          }
          sends_.emplace_back(Open{.scope = WireScopeOf(options_.scope),
                                   .name = options_.name,
                                   .schema = tree_});
          awaiting_.push_back(
              Await{.kind = Awaiting::kOpen, .write = 0, .keys = {}});
          return true;
        } else if constexpr (std::is_same_v<Held, Refused>) {
          OnRefused(held.refusal);
          return true;
        } else if constexpr (std::is_same_v<Held, Opened>) {
          return OnOpened(held, now_ms);
        } else if constexpr (std::is_same_v<Held, Written>) {
          return OnWritten(held);
        } else {
          return OnChanged(held);
        }
      },
      message);
}

}  // namespace solibre::config
