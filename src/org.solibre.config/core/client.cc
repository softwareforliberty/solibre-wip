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

void ClientSession::Connected(double /*now_ms*/) {
  connected_ = true;
  open_ready_ = false;
  awaiting_.clear();
  sends_.emplace_back(Hello{.lowest = kProtocolVersion,
                            .highest = kProtocolVersion,
                            .app = options_.app});
  awaiting_.push_back(Await{.kind = Awaiting::kHello, .write = 0, .keys = {}});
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

bool ClientSession::Synced() const {
  const bool merged = std::ranges::any_of(pending_, [](const auto &entry) {
    return entry.second.state == PendingState::kMerged;
  });
  return CanSend() && awaiting_.empty() && !merged;
}

void ClientSession::OnOpened(const Opened &opened, double now_ms) {
  if (!awaiting_.empty()) {
    awaiting_.pop_front();
  }
  server_ = opened.values;
  handle_ = opened.handle;
  open_ready_ = true;
  Recompute();
  // What the server hasn't acknowledged goes on, merged (R17).
  ScheduleSend(now_ms);
}

void ClientSession::OnWritten(const Written &written) {
  if (awaiting_.empty() || awaiting_.front().kind != Awaiting::kWrite) {
    return;
  }
  const Await await = std::move(awaiting_.front());
  awaiting_.pop_front();
  for (const auto &[key, value] : await.keys) {
    const auto rejected = std::ranges::find(
        written.rejected, tree_.Key(key).path, &KeyValue::path);
    // The server holds this write's value, or for a rejected key its own.
    server_[key] = rejected != written.rejected.end() ? rejected->value : value;
    const auto pending = pending_.find(key);
    if (pending != pending_.end() &&
        pending->second.state == PendingState::kSent &&
        pending->second.write == await.write) {
      pending_.erase(pending);
    }
  }
  Recompute();
}

void ClientSession::OnChanged(const Changed &changed) {
  for (const KeyValue &entry : changed.changed) {
    server_[KeyIndex(tree_, entry.path)] = entry.value;
  }
  Recompute();
}

bool ClientSession::Received(const ServerMessage &message, double now_ms) {
  std::visit(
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
        } else if constexpr (std::is_same_v<Held, Opened>) {
          OnOpened(held, now_ms);
        } else if constexpr (std::is_same_v<Held, Written>) {
          OnWritten(held);
        } else if constexpr (std::is_same_v<Held, Changed>) {
          OnChanged(held);
        }
      },
      message);
  return true;
}

}  // namespace solibre::config
