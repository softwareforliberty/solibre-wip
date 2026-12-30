#include "service/sys/service.h"

#include <fcntl.h>
#include <sys/epoll.h>  // NOLINT(misc-include-cleaner)
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#include "core/protocol.h"
#include "kit/clock.h"
#include "kit/event_loop.h"
#include "kit/seqpacket.h"
#include "kit/unique_fd.h"
#include "service/core/configs.h"
#include "service/core/hub.h"
#include "service/core/messages.h"
#include "service/core/ports.h"
#include "service/sys/watcher.h"

namespace solibre::config {

namespace {

// The most messages one connection has taken in a turn, so that a client that
// never stops sending can't keep the others waiting (R46): the rest are read
// the next time the loop finds the socket readable.
constexpr int kMessagesPerTurn = 64;
// What a send leaves to close, or a close leaves to send, settles in a few
// rounds: a refusal goes out before the connection ends.
constexpr int kSettleRounds = 4;

}  // namespace

Service::Service(kit::EventLoop &loop, kit::UniqueFd listener, Hub &hub,
                 Configs &configs, Watcher &watcher, Log &log,
                 std::string socket_path)
    : loop_(loop),
      listener_(std::move(listener)),
      hub_(hub),
      configs_(configs),
      watcher_(watcher),
      log_(log),
      socket_path_(std::move(socket_path)) {}

int Service::Run() {
  // R52: any other fatal error is logged, and the exit status is 1.
  const auto listening =
      loop_.Watch(listener_.Get(), [this](std::uint32_t) { OnAccept(); });
  const auto watching =
      loop_.Watch(watcher_.Fd(), [this](std::uint32_t) { OnWatch(); });
  if (!listening.has_value() || !watching.has_value()) {
    log_.Line(messages::Fatal(
        "watch", listening.has_value() ? watching.error() : listening.error()));
    return 1;
  }
  loop_.OnTimer([this] { OnTimer(); });
  Settle();
  const int status = loop_.Run();
  // R52: every unwritten change, then the socket.
  configs_.FlushAll(kit::NowMs());
  ::unlinkat(AT_FDCWD, socket_path_.c_str(), 0);
  return status;
}

void Service::OnAccept() {
  // One connection a turn: the listener is level-triggered, so the loop comes
  // back for the next, and never waits for one that isn't there.
  auto accepted = kit::Accept(listener_.Get());
  if (!accepted.has_value()) {
    return;
  }
  const ConnId conn = next_++;
  if (!hub_.Accepted(conn, accepted->uid, kit::NowMs())) {
    return;
  }
  const int fd = accepted->fd.Get();
  connections_.emplace(
      conn, Connection{.fd = std::move(accepted->fd), .writable = false});
  if (!loop_
           .Watch(fd, [this, conn](
                          std::uint32_t events) { OnConnection(conn, events); })
           .has_value()) {
    // A connection the loop can't watch can't be served.
    hub_.HungUp(conn, kit::NowMs());
    connections_.erase(conn);
    return;
  }
  // The connection's hello is due (R47), which the timer must know.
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
    auto incoming = kit::Receive(found->second.fd.Get(), kMaxMessageBytes);
    if (!incoming.has_value()) {
      if (incoming.error() != EAGAIN) {
        hub_.HungUp(conn, kit::NowMs());
        Close(conn);
      }
      return;
    }
    Packet packet;
    packet.bytes = std::move(incoming->bytes);
    packet.truncated = incoming->truncated;
    packet.had_control = incoming->had_control;
    packet.closed = incoming->closed;
    hub_.Received(conn, packet, kit::NowMs());
    if (packet.closed) {
      Close(conn);
      return;
    }
  }
}

void Service::OnWatch() {
  for (const Address &address : watcher_.Drain()) {
    hub_.FileChanged(address, kit::NowMs());
  }
  Settle();
}

void Service::OnTimer() {
  hub_.Tick(kit::NowMs());
  Settle();
}

Service::Sent Service::SendQueued(ConnId conn, Connection &connection) {
  const int fd = connection.fd.Get();
  Sent state;
  while (const auto front = hub_.Front(conn)) {
    if (!connection.shut) {
      const auto sent = kit::Send(fd, *front, std::nullopt);
      if (sent.has_value()) {
        hub_.Pop(conn);
        continue;
      }
      if (sent.error() == EAGAIN) {
        state.blocked = true;
        break;
      }
      if (sent.error() != EPIPE && sent.error() != ECONNRESET) {
        // Not a peer that is gone or has stopped reading: the connection is
        // ended, after what it has sent is read.
        Receive(conn);
        if (connections_.contains(conn)) {
          hub_.HungUp(conn, kit::NowMs());
          Close(conn);
        }
        state.ended = true;
        return state;
      }
      connection.shut = true;
      state.failed = true;
    }
    // Nothing more reaches a peer that has stopped reading, so what is held
    // for it is dropped.
    hub_.Pop(conn);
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
  hub_.Flushed(conn, kit::NowMs());
  if (state.failed) {
    // The peer may still have messages unread, such as the last write and
    // the close of a client that is going: read them, and the connection is
    // ended when the receive side says the peer is gone.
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
    // A connection the hub ended gets one last try to send what it holds,
    // such as the refusal that ended it.
    for (const ConnId conn : ended) {
      Flush(conn);
      Close(conn);
      hub_.Closed(conn);
    }
  }
  if (const auto due = hub_.NextDue(); due.has_value()) {
    loop_.ArmTimer(*due);
  } else {
    loop_.DisarmTimer();
  }
}

}  // namespace solibre::config
