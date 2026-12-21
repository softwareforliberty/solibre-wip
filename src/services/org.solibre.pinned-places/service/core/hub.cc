#include "service/core/hub.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "core/pin_list.h"
#include "core/wire.h"
#include "service/core/keeper.h"
#include "service/core/messages.h"
#include "service/core/ports.h"

namespace solibre::pinned_places::service {

namespace {

// The one protocol version the service speaks (R14).
constexpr std::uint16_t kVersion = 1;

constexpr std::string_view kTooLong = "message too long";
constexpr std::string_view kBeforeHello = "message before hello";
constexpr std::string_view kSecondHello = "second hello";
constexpr std::string_view kNoHello = "no hello within 5 seconds";
constexpr std::string_view kOverfull = "more than 64 answers or 64 KiB held";

// Whether the client speaks the version.
bool Speaks(const Hello &hello) {
  return hello.low <= kVersion && kVersion <= hello.high;
}

}  // namespace

Hub::Hub(Keeper &keeper, Log &log, Uid app)
    : keeper_(keeper), log_(log), app_(app) {}

bool Hub::Accepted(ConnId conn, Uid uid, double now_ms) {
  if (uid != 0 && uid != app_) {
    log_.Line(messages::Refused(uid));
    return false;
  }
  if (connections_.size() >= kMostConnections) {
    return false;
  }
  Connection &connection = connections_[conn];
  connection.uid = uid;
  connection.accepted_ms = now_ms;
  return true;
}

void Hub::Received(ConnId conn, const Inbound &packet, double /*now_ms*/) {
  const auto found = connections_.find(conn);
  if (found == connections_.end() || found->second.closing) {
    return;
  }
  if (packet.truncated) {
    End(conn, kTooLong);
    return;
  }
  const auto event = DecodeClient(packet.bytes, packet.had_control);
  if (!event) {
    End(conn, event.error().problem);
    return;
  }
  if (const auto *hello = std::get_if<pinned_places::Hello>(&*event)) {
    OnHello(conn, found->second, *hello);
  } else {
    OnRequest(conn, found->second, std::get<pinned_places::Request>(*event));
  }
}

void Hub::StoredChanged(const std::vector<std::string> &values) {
  if (const std::optional<List> list = keeper_.Stored(values)) {
    Announce(*list, std::nullopt);
  }
}

void Hub::SendFailed(ConnId conn) {
  const auto found = connections_.find(conn);
  if (found != connections_.end()) {
    found->second.send_failed = true;
    found->second.outbox.Clear();
  }
}

void Hub::Closed(ConnId conn) {
  connections_.erase(conn);
  std::erase(dirty_, conn);
}

void Hub::Tick(double now_ms) {
  std::vector<ConnId> late;
  for (const auto &[conn, connection] : connections_) {
    if (!connection.welcomed && !connection.closing &&
        now_ms - connection.accepted_ms >= kHelloWaitMs) {
      late.push_back(conn);
    }
  }
  for (const ConnId conn : late) {
    End(conn, kNoHello);
  }
}

std::optional<double> Hub::NextDue() const {
  std::optional<double> due;
  for (const auto &entry : connections_) {
    const Connection &connection = entry.second;
    if (connection.welcomed || connection.closing) {
      continue;
    }
    const double at = connection.accepted_ms + kHelloWaitMs;
    due = due.has_value() ? std::min(*due, at) : at;
  }
  return due;
}

std::vector<ConnId> Hub::TakeDirty() { return std::exchange(dirty_, {}); }

std::vector<ConnId> Hub::TakeEnded() { return std::exchange(ended_, {}); }

const Packet *Hub::Front(ConnId conn) const {
  const auto found = connections_.find(conn);
  return found == connections_.end() ? nullptr : found->second.outbox.Front();
}

void Hub::Pop(ConnId conn) {
  const auto found = connections_.find(conn);
  if (found == connections_.end()) {
    return;
  }
  found->second.outbox.Pop();
  // A connection ended with a packet to flush goes once it is flushed.
  if (found->second.closing && found->second.outbox.Empty()) {
    connections_.erase(found);
    ended_.push_back(conn);
  }
}

void Hub::OnHello(ConnId conn, Connection &connection,
                  const pinned_places::Hello &hello) {
  if (connection.welcomed) {
    End(conn, kSecondHello);
    return;
  }
  if (Speaks(hello)) {
    connection.welcomed = true;
    Tell(conn, connection, EncodeWelcome(kVersion, keeper_.Current()), false);
    return;
  }
  connection.closing = true;
  Tell(conn, connection, EncodeVersionRefused(), false);
}

void Hub::OnRequest(ConnId conn, Connection &connection,
                    const pinned_places::Request &request) {
  if (!connection.welcomed) {
    End(conn, kBeforeHello);
    return;
  }
  const Applied applied = keeper_.Apply(request);
  Answer answer{.refused = std::nullopt, .list = applied.list};
  if (!applied.result) {
    answer.refused = applied.result.error();
  }
  Tell(conn, connection, EncodeAnswer(answer), false);
  if (applied.result.value_or(false)) {
    Announce(applied.list, conn);
  }
  if (connection.outbox.Overfull()) {
    End(conn, kOverfull);
  }
}

void Hub::Tell(ConnId conn, Connection &connection, Packet packet,
               bool changed) {
  if (connection.send_failed) {
    return;
  }
  if (changed) {
    connection.outbox.PushChanged(std::move(packet));
  } else {
    connection.outbox.PushAnswer(std::move(packet));
  }
  if (std::ranges::find(dirty_, conn) == dirty_.end()) {
    dirty_.push_back(conn);
  }
}

// R6, R10: `changed` to each welcomed connection but `except`; one that holds
// too much is then ended.
void Hub::Announce(const List &list, std::optional<ConnId> except) {
  std::vector<ConnId> overfull;
  for (auto &[conn, connection] : connections_) {
    if (conn == except || !connection.welcomed || connection.closing) {
      continue;
    }
    Tell(conn, connection, EncodeChanged(list), true);
    if (connection.outbox.Overfull()) {
      overfull.push_back(conn);
    }
  }
  for (const ConnId conn : overfull) {
    End(conn, kOverfull);
  }
}

// R15, R16: logs why, drops what is held and gives the connection to close.
void Hub::End(ConnId conn, std::string_view problem) {
  const auto found = connections_.find(conn);
  if (found == connections_.end()) {
    return;
  }
  log_.Line(messages::Ended(found->second.uid, problem));
  connections_.erase(found);
  std::erase(dirty_, conn);
  ended_.push_back(conn);
}

}  // namespace solibre::pinned_places::service
