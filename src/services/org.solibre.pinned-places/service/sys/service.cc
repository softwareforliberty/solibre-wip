#include "service/sys/service.h"

#include <sys/epoll.h>  // NOLINT(misc-include-cleaner)
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "core/wire.h"
#include "kit/clock.h"
#include "kit/event_loop.h"
#include "kit/seqpacket.h"
#include "kit/unique_fd.h"
#include "service/core/hub.h"
#include "service/core/keeper.h"
#include "service/core/messages.h"
#include "service/core/ports.h"
#include "service/sys/socket.h"
#include "service/sys/stored_list.h"

namespace solibre::pinned_places::service {

namespace {

// The most bytes of a message a client may send (the spec's Limits); a longer
// one is cut and the hub ends the connection.
constexpr std::size_t kMostMessageBytes = std::size_t{32} * 1024;
// The most messages one connection has taken in a turn, so that a client that
// never stops sending can't keep the others waiting: the rest are read the
// next time the loop finds the socket readable.
constexpr int kMessagesPerTurn = 64;
// What a send leaves to close, or a close leaves to send, settles in a few
// rounds: an answer goes out before the connection ends.
constexpr int kSettleRounds = 4;
// R21: how long `SIGTERM` waits for the config to be synced.
constexpr std::chrono::seconds kSyncedWait{1};

}  // namespace

Service::Service(kit::EventLoop &loop, Hub &hub, Keeper &keeper,
                 StoredList &config, Log &log, std::string socket_path,
                 EnterSandbox enter_sandbox)
    : loop_(loop),
      hub_(hub),
      keeper_(keeper),
      config_(config),
      log_(log),
      socket_path_(std::move(socket_path)),
      enter_sandbox_(std::move(enter_sandbox)) {}

int Service::Run() {
  // R10: a change the config brings from elsewhere, once the list is loaded.
  config_.OnChange([this](const std::vector<std::string> &values) {
    if (started_) {
      hub_.StoredChanged(values);
    }
  });
  // R11: until the config is synced, only its descriptor is watched.
  if (const int fd = config_.EventFd(); fd >= 0) {
    if (const auto watching =
            loop_.Watch(fd, [this](std::uint32_t) { OnConfig(); });
        !watching.has_value()) {
      Fail("watch", watching.error());
      return 1;
    }
  }
  loop_.OnTimer([this] { OnTimer(); });
  OnConfig();
  const int status = loop_.Run();
  if (status == 0) {
    // R21: a second for the config to be synced, so that a pin made just
    // before is kept.
    config_.AwaitSynced(std::chrono::steady_clock::now() + kSyncedWait);
  }
  if (listening_.folder.Valid()) {
    // The file may be gone already.
    static_cast<void>(
        ::unlinkat(listening_.folder.Get(), listening_.name.c_str(), 0));
  }
  return status;
}

void Service::OnConfig() {
  config_.Dispatch();
  if (!started_ && config_.Synced()) {
    Start();
  } else {
    Settle();
  }
}

void Service::Start() {
  keeper_.Load(config_.Values());
  auto listening = OpenSocket(socket_path_, log_);
  if (!listening.has_value()) {
    loop_.Stop(1);
    return;
  }
  listening_ = std::move(*listening);
  if (const auto entered = enter_sandbox_(); !entered.has_value()) {
    Fail("sandbox", entered.error());
    return;
  }
  const auto watching = loop_.Watch(listening_.listener.Get(),
                                    [this](std::uint32_t) { OnAccept(); });
  if (!watching.has_value()) {
    Fail("watch", watching.error());
    return;
  }
  started_ = true;
  Settle();
}

void Service::Fail(const std::string &what, int error) {
  log_.Line(messages::Fatal(what, std::generic_category().message(error)));
  loop_.Stop(1);
}

void Service::OnAccept() {
  // One connection a turn: the listener is level-triggered, so the loop comes
  // back for the next, and never waits for one that isn't there.
  // jscpd:ignore-start (a counterpart of the config service's, each bundle
  // keeping its own)
  auto accepted = kit::Accept(listening_.listener.Get());
  if (!accepted.has_value()) {
    return;
  }
  const ConnId conn = next_++;
  if (!hub_.Accepted(conn, accepted->uid, kit::NowMs())) {
    return;
  }
  const int fd = accepted->fd.Get();
  connections_.emplace(conn, Connection{.fd = std::move(accepted->fd),
                                        .writable = false,
                                        .shut = false});
  if (!loop_
           .Watch(fd, [this, conn](
                          std::uint32_t events) { OnConnection(conn, events); })
           .has_value()) {
    // A connection the loop can't watch can't be served.
    hub_.Closed(conn);
    connections_.erase(conn);
    return;
  }
  // The connection's hello is due (R15), which the timer must know.
  Settle();
}

void Service::OnConnection(ConnId conn, std::uint32_t events) {
  // What the peer sent is read before anything is sent to it, so a client
  // that has shut its reading side after its last message is heard first.
  if ((events & (EPOLLIN | EPOLLHUP | EPOLLERR)) != 0) {
    Receive(conn);
  }
  if ((events & EPOLLOUT) != 0) {
    Flush(conn);
  }
  Settle();
}

void Service::Receive(ConnId conn) {
  for (int taken = 0; taken < kMessagesPerTurn; ++taken) {
    const auto found = connections_.find(conn);
    if (found == connections_.end()) {
      return;
    }
    auto incoming = kit::Receive(found->second.fd.Get(), kMostMessageBytes);
    if (!incoming.has_value()) {
      if (incoming.error() != EAGAIN) {
        hub_.Closed(conn);
        Close(conn);
      }
      return;
    }
    if (incoming->closed) {
      hub_.Closed(conn);
      Close(conn);
      return;
    }
    Inbound packet;
    packet.bytes = std::move(incoming->bytes);
    packet.truncated = incoming->truncated;
    packet.had_control = incoming->had_control;
    hub_.Received(conn, packet, kit::NowMs());
  }
}

void Service::OnTimer() {
  hub_.Tick(kit::NowMs());
  Settle();
}

Service::Sent Service::SendQueued(ConnId conn, Connection &connection) {
  const int fd = connection.fd.Get();
  Sent state;
  while (const Packet *front = hub_.Front(conn)) {
    if (connection.shut) {
      hub_.Pop(conn);
      continue;
    }
    const auto sent = kit::Send(fd, *front, std::nullopt);
    if (sent.has_value()) {
      hub_.Pop(conn);
      continue;
    }
    if (sent.error() == EAGAIN) {
      state.blocked = true;
      break;
    }
    // R16: a peer that is gone or has stopped reading gets nothing more, and
    // is read until it closes. Any other failure ends the connection.
    if (sent.error() != EPIPE && sent.error() != ECONNRESET) {
      hub_.Closed(conn);
      Close(conn);
      state.ended = true;
      return state;
    }
    connection.shut = true;
    state.failed = true;
    hub_.SendFailed(conn);
  }
  return state;
}

void Service::Flush(ConnId conn) {
  const auto found = connections_.find(conn);
  if (found == connections_.end()) {
    return;
  }
  Connection &connection = found->second;
  const Sent state = SendQueued(conn, connection);
  if (state.ended) {
    return;
  }
  if (state.blocked != connection.writable) {
    loop_.SetWritable(connection.fd.Get(), state.blocked);
    connection.writable = state.blocked;
  }
  if (state.failed) {
    // The peer may still have messages unread, such as the last write and the
    // close of a client that is going.
    Receive(conn);
  }
}

void Service::Close(ConnId conn) {
  const auto found = connections_.find(conn);
  if (found == connections_.end()) {
    return;
  }
  loop_.Unwatch(found->second.fd.Get());
  connections_.erase(found);
}

void Service::Settle() {
  for (int round = 0; round < kSettleRounds; ++round) {
    const auto dirty = hub_.TakeDirty();
    const auto ended = hub_.TakeEnded();
    if (dirty.empty() && ended.empty()) {
      break;
    }
    for (const ConnId conn : dirty) {
      Flush(conn);
    }
    // jscpd:ignore-end
    for (const ConnId conn : ended) {
      Close(conn);
    }
  }
  if (const auto due = hub_.NextDue(); due.has_value()) {
    loop_.ArmTimer(*due);
  } else {
    loop_.DisarmTimer();
  }
}

}  // namespace solibre::pinned_places::service
