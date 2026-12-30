#include "configs.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/schema.h"
#include "core/types.h"
#include "core/values.h"
#include "entry.h"
#include "messages.h"
#include "ports.h"

namespace solibre::config {

std::size_t Configs::ClientsOfApp(const std::string &app) const {
  std::size_t count = 0;
  for (auto it = entries_.lower_bound(EntryKey{
           .app = app, .scope = Scope::kEdition, .version = 0, .name = {}});
       it != entries_.end() && it->first.app == app; ++it) {
    count += it->second.ClientCount();
  }
  return count;
}

std::size_t Configs::OpenOn(std::uint32_t conn) const {
  const auto first = clients_.lower_bound(ClientRef{.conn = conn, .handle = 0});
  const auto last =
      clients_.lower_bound(ClientRef{.conn = conn + 1, .handle = 0});
  return static_cast<std::size_t>(std::distance(first, last));
}

void Configs::DropIfDone(std::map<EntryKey, Entry>::iterator found) {
  const Entry &entry = found->second;
  if (!entry.HasClients()) {
    ports_.watches.Unwatch(entry.Where());
    if (!entry.ClientKeysUnwritten()) {
      entries_.erase(found);
    }
  }
}

bool Configs::TooManyFailing(CapClass cap_class) const {
  if (cap_class == CapClass::kExempt) {
    return false;
  }
  std::size_t failing = 0;
  std::size_t failing_for_app = 0;
  for (const auto &[key, entry] : entries_) {
    if (entry.Failing()) {
      ++failing;
      failing_for_app += entry.LastWriteClass() == CapClass::kApp ? 1 : 0;
    }
  }
  return failing >= kMaxFailing ||
         (cap_class == CapClass::kApp && failing_for_app >= kMaxFailingForApp);
}

std::expected<std::map<Configs::EntryKey, Entry>::iterator, OpenProblem>
Configs::Admit(CapClass cap_class, const Address &address,
               const SchemaTree &tree, double now,
               std::vector<Notice> &notices) {
  const std::vector<std::string> names = ports_.files.StoredNames(address);
  if (names.size() >= kNamesPerApp &&
      std::ranges::find(names, address.name) == names.end()) {
    return std::unexpected(OpenProblem::kTooManyNames);
  }
  if (TooManyFailing(cap_class)) {
    return std::unexpected(OpenProblem::kTooManyKept);
  }
  const auto found =
      entries_.emplace(KeyOf(address), Entry(address, tree)).first;
  if (found->second.Load(ports_, LoadCause::kFirst, now, notices)) {
    found->second.WriteNow(ports_, now, notices);
  }
  return found;
}

void Configs::Reload(Entry &entry, const SchemaTree &tree, double now,
                     std::vector<Notice> &notices) {
  // R38: once no client that opened it with its schema has it open and its
  // changes are written, this open sets the schema afresh.
  const bool afresh = !entry.HasSharers() && !entry.Unwritten() &&
                      !SameShape(entry.Schema(), tree);
  if (afresh) {
    entry.SetSchemaAfresh(tree);
  }
  const LoadCause cause = afresh ? LoadCause::kFirst : LoadCause::kOpen;
  if (entry.Load(ports_, cause, now, notices)) {
    entry.WriteNow(ports_, now, notices);
  }
}

std::expected<OpenedConfig, OpenProblem> Configs::Open(ClientRef client,
                                                       CapClass cap_class,
                                                       const Address &address,
                                                       const SchemaTree &tree,
                                                       double now) {
  if (ClientsOfApp(address.app) >= kClientsPerApp) {
    return std::unexpected(OpenProblem::kTooManyForApp);
  }
  OpenedConfig result;
  auto found = entries_.find(KeyOf(address));
  if (found == entries_.end()) {
    const auto admitted = Admit(cap_class, address, tree, now, result.notices);
    if (!admitted.has_value()) {
      return std::unexpected(admitted.error());
    }
    found = *admitted;
  } else {
    Reload(found->second, tree, now, result.notices);
  }
  Entry &entry = found->second;
  clients_.emplace(client,
                   ClientInfo{.key = KeyOf(address), .cap_class = cap_class});
  // R30: a kept config was unwatched when its last client closed, and its
  // load above ran before this client was held.
  ports_.watches.Watch(address);
  if (SameShape(entry.Schema(), tree)) {
    entry.AddSharer(client);
    result.values = entry.Held();
    return result;
  }
  entry.AddConflicted(client, tree);
  ports_.log.Line(messages::SchemaConflict(address));
  result.values = Defaults(tree);
  return result;
}

std::expected<WriteResult, WriteProblem> Configs::Write(
    ClientRef client, const std::vector<PathValue> &keys, double now) {
  const auto info = clients_.find(client);
  if (info == clients_.end()) {
    return WriteResult{};
  }
  return entries_.at(info->second.key)
      .Write(client, info->second.cap_class, keys, now);
}

std::vector<Notice> Configs::Close(ClientRef client, double now) {
  std::vector<Notice> notices;
  const auto info = clients_.find(client);
  if (info == clients_.end()) {
    return notices;
  }
  const auto found = entries_.find(info->second.key);
  clients_.erase(info);
  Entry &entry = found->second;
  entry.Remove(client);
  entry.WriteNow(ports_, now, notices);
  DropIfDone(found);
  return notices;
}

std::vector<Notice> Configs::CloseAll(std::uint32_t conn, double now) {
  std::vector<ClientRef> held;
  for (auto it = clients_.lower_bound(ClientRef{.conn = conn, .handle = 0});
       it != clients_.end() && it->first.conn == conn; ++it) {
    held.push_back(it->first);
  }
  std::vector<Notice> notices;
  for (const ClientRef &client : held) {
    std::vector<Notice> closed = Close(client, now);
    std::ranges::move(closed, std::back_inserter(notices));
  }
  return notices;
}

void Configs::FileEvent(const Address &address, double now) {
  const auto found = entries_.find(KeyOf(address));
  if (found != entries_.end()) {
    found->second.FileEvent(now);
  }
}

void Configs::FlushAll(double now) {
  // Every unwritten config goes to the disk in one batch, so its syncs are
  // shared; a write that failed is tried once more, in a batch of its own.
  FlushBatch(now);
  FlushBatch(now);
}

void Configs::FlushBatch(double now) {
  std::vector<Notice> ignored;
  std::vector<Entry *> flushed;
  std::vector<PendingWrite> batch;
  const auto flush = [&] {
    const auto results = ports_.files.Flush(batch);
    for (std::size_t at = 0; at < flushed.size(); ++at) {
      flushed[at]->FinishWrite(ports_, now, results[at]);
    }
    flushed.clear();
    batch.clear();
  };
  for (auto &[key, entry] : entries_) {
    std::optional<std::string> text = entry.PrepareWrite(ports_, now, ignored);
    if (!text.has_value()) {
      continue;
    }
    flushed.push_back(&entry);
    batch.push_back(
        PendingWrite{.address = entry.Where(), .text = std::move(*text)});
    if (batch.size() == kFlushChunk) {
      flush();
    }
  }
  if (!batch.empty()) {
    flush();
  }
}

std::vector<Notice> Configs::Tick(double now) {
  std::vector<Notice> notices;
  for (auto it = entries_.begin(); it != entries_.end();) {
    const auto current = it++;
    current->second.Act(ports_, now, notices);
    DropIfDone(current);
  }
  return notices;
}

std::optional<double> Configs::NextDue() const {
  std::optional<double> due;
  for (const auto &[key, entry] : entries_) {
    const std::optional<double> at = entry.Due();
    if (at.has_value() && (!due.has_value() || *at < *due)) {
      due = at;
    }
  }
  return due;
}

}  // namespace solibre::config
