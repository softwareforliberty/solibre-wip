#include "hub.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "access.h"
#include "configs.h"
#include "core/names.h"
#include "core/protocol.h"
#include "core/schema.h"
#include "core/types.h"
#include "entry.h"
#include "messages.h"
#include "ports.h"

namespace solibre::config {

namespace {

// The protocol version the server speaks (R44).
constexpr std::uint16_t kProtocolVersion = 1;
constexpr double kWriteWindowMs = 1000;

std::string_view RefusalName(WireRefusal refusal) {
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
      return "limit";
  }
  return "limit";
}

std::vector<PathValue> PathValues(const std::vector<KeyValue> &keys) {
  std::vector<PathValue> paths;
  paths.reserve(keys.size());
  std::ranges::transform(
      keys, std::back_inserter(paths), [](const KeyValue &key) {
        return PathValue{.path = key.path, .value = key.value};
      });
  return paths;
}

std::vector<KeyValue> KeyValues(const std::vector<PathValue> &paths) {
  std::vector<KeyValue> keys;
  keys.reserve(paths.size());
  std::ranges::transform(
      paths, std::back_inserter(keys), [](const PathValue &path) {
        return KeyValue{.path = path.path, .value = path.value};
      });
  return keys;
}

}  // namespace

std::size_t Hub::LimitedCount() const {
  return static_cast<std::size_t>(
      std::ranges::count_if(conns_, [](const auto &held) {
        return held.second.cap_class != CapClass::kExempt;
      }));
}

bool Hub::Accepted(ConnId conn, Uid uid, double now) {
  if (conns_.size() >= kMaxConnections) {
    return false;
  }
  const CapClass cap_class = policy_.ClassOf(uid);
  if (cap_class != CapClass::kExempt &&
      LimitedCount() >= kMaxLimitedConnections) {
    return false;
  }
  Conn state;
  state.uid = uid;
  state.cap_class = cap_class;
  state.hello_due = now + kHelloWaitMs;
  conns_.emplace(conn, std::move(state));
  return true;
}

void Hub::Push(ConnId id, Conn &conn, const ServerMessage &message,
               double now) {
  conn.out.PushReply(message);
  dirty_.insert(id);
  EndIfOverfull(id, conn, now);
}

// Ending a connection delivers what its closed configs tell the others, which
// may end another; each connection ends once, so the chain is bounded.
// NOLINTNEXTLINE(misc-no-recursion)
void Hub::EndIfOverfull(ConnId id, const Conn &conn, double now) {
  if (conn.out.Overfull()) {
    End(id, "more replies held than the connection takes", now);
  }
}

// NOLINTNEXTLINE(misc-no-recursion)
void Hub::Deliver(const std::vector<Notice> &notices, double now) {
  for (const Notice &notice : notices) {
    const auto found = conns_.find(notice.to.conn);
    if (found != conns_.end() && !found->second.ended) {
      found->second.out.PushChanged(notice.to.handle, KeyValues(notice.changed),
                                    found->second.blocked);
      dirty_.insert(notice.to.conn);
      EndIfOverfull(notice.to.conn, found->second, now);
    }
  }
}

// NOLINTNEXTLINE(misc-no-recursion)
void Hub::End(ConnId id, const std::string &problem, double now) {
  const auto found = conns_.find(id);
  if (found == conns_.end() || found->second.ended) {
    return;
  }
  log_.Line(messages::Ended(found->second.uid, problem));
  found->second.ended = true;
  ended_.push_back(id);
  // R21: a connection's unwritten changes are written when it ends.
  Deliver(configs_.CloseAll(id, now), now);
}

void Hub::HungUp(ConnId conn, double now) {
  Deliver(configs_.CloseAll(conn, now), now);
  conns_.erase(conn);
  dirty_.erase(conn);
}

void Hub::Closed(ConnId conn) {
  conns_.erase(conn);
  dirty_.erase(conn);
}

void Hub::Flushed(ConnId conn, double now) {
  const auto found = conns_.find(conn);
  if (found == conns_.end()) {
    return;
  }
  found->second.blocked = !found->second.out.Empty();
  EndIfOverfull(conn, found->second, now);
}

void Hub::Refuse(ConnId id, Conn &conn, WireRefusal refusal, double now) {
  log_.Line(messages::Refused(conn.uid, conn.app, RefusalName(refusal)));
  Push(id, conn, ServerMessage(Refused{.refusal = refusal}), now);
}

void Hub::RefuseHello(ConnId id, Conn &conn, const std::string &app,
                      WireRefusal refusal, double now) {
  // The app id is the client's own, so the line writes it only once it is one.
  log_.Line(messages::Refused(conn.uid, app, RefusalName(refusal)));
  Push(id, conn, ServerMessage(Refused{.refusal = refusal}), now);
  conn.ended = true;
  ended_.push_back(id);
  Deliver(configs_.CloseAll(id, now), now);
}

void Hub::OnHello(ConnId id, Conn &conn, const Hello &hello, double now) {
  if (conn.hello) {
    End(id, "a second hello", now);
    return;
  }
  if (hello.lowest > hello.highest || hello.lowest > kProtocolVersion ||
      hello.highest < kProtocolVersion) {
    RefuseHello(id, conn, hello.app, WireRefusal::kUnsupportedVersion, now);
  } else if (!IsAppId(hello.app)) {
    RefuseHello(id, conn, hello.app, WireRefusal::kInvalidName, now);
  } else if (!policy_.MayUse(conn.uid, hello.app)) {
    RefuseHello(id, conn, hello.app, WireRefusal::kNotPermitted, now);
  } else {
    conn.hello = true;
    conn.app = hello.app;
    Push(id, conn, ServerMessage(Welcome{.version = kProtocolVersion}), now);
  }
}

void Hub::OnOpen(ConnId id, Conn &conn, const Open &open, double now) {
  if (open.scope == WireScope::kUser) {
    Refuse(id, conn, WireRefusal::kNotPermitted, now);
    return;
  }
  if (!IsConfigName(open.name)) {
    Refuse(id, conn, WireRefusal::kInvalidName, now);
    return;
  }
  if (configs_.OpenOn(id) >= kConfigsPerConnection) {
    Refuse(id, conn, WireRefusal::kLimit, now);
    return;
  }
  if (!Check(open.schema).has_value()) {
    Refuse(id, conn, WireRefusal::kInvalidSchema, now);
    return;
  }
  const Address address{.scope = open.scope == WireScope::kMachine
                                     ? Scope::kMachine
                                     : Scope::kEdition,
                        .app = conn.app,
                        .version = open.schema.version,
                        .name = open.name};
  const ClientRef client{.conn = id, .handle = conn.next_handle};
  auto opened =
      configs_.Open(client, conn.cap_class, address, open.schema, now);
  if (!opened.has_value()) {
    Refuse(id, conn, WireRefusal::kLimit, now);
    return;
  }
  ++conn.next_handle;
  Push(id, conn,
       ServerMessage(Opened{.handle = client.handle,
                            .values = std::move(opened->values)}),
       now);
  Deliver(opened->notices, now);
}

void Hub::OnWrite(ConnId id, Conn &conn, const Write &write, double now) {
  const ClientRef client{.conn = id, .handle = write.handle};
  if (!configs_.Holds(client)) {
    End(id, "a handle the connection doesn't hold", now);
    return;
  }
  if (now - conn.window_start >= kWriteWindowMs) {
    conn.window_start = now;
    conn.writes = 0;
  }
  if (++conn.writes > kWritesPerSecond) {
    Refuse(id, conn, WireRefusal::kLimit, now);
    return;
  }
  auto written = configs_.Write(client, PathValues(write.keys), now);
  if (!written.has_value()) {
    if (written.error() == WriteProblem::kUnknownKey) {
      // The path is the client's, so the line leaves it out (R39).
      End(id, "a write naming a key path its schema lacks", now);
    } else {
      Refuse(id, conn, WireRefusal::kLimit, now);
    }
    return;
  }
  Push(id, conn,
       ServerMessage(Written{.handle = write.handle,
                             .rejected = KeyValues(written->rejected)}),
       now);
  Deliver(written->notices, now);
}

void Hub::OnClose(ConnId id, Conn & /*conn*/, const Close &close, double now) {
  const ClientRef client{.conn = id, .handle = close.handle};
  if (!configs_.Holds(client)) {
    End(id, "a handle the connection doesn't hold", now);
    return;
  }
  Deliver(configs_.Close(client, now), now);
}

void Hub::Dispatch(ConnId id, Conn &conn, const ClientMessage &message,
                   double now) {
  if (!conn.hello && !std::holds_alternative<Hello>(message)) {
    End(id, "a message before hello", now);
    return;
  }
  std::visit(
      [&](const auto &held) {
        using Held = std::decay_t<decltype(held)>;
        if constexpr (std::is_same_v<Held, Hello>) {
          OnHello(id, conn, held, now);
        } else if constexpr (std::is_same_v<Held, Open>) {
          OnOpen(id, conn, held, now);
        } else if constexpr (std::is_same_v<Held, Write>) {
          OnWrite(id, conn, held, now);
        } else {
          OnClose(id, conn, held, now);
        }
      },
      message);
}

void Hub::Received(ConnId conn, const Packet &packet, double now) {
  const auto found = conns_.find(conn);
  if (found == conns_.end() || found->second.ended) {
    return;
  }
  if (packet.closed) {
    HungUp(conn, now);
    return;
  }
  if (packet.truncated) {
    End(conn, "a message of more than 64 KiB", now);
    return;
  }
  if (packet.had_control) {
    End(conn, "a message carrying descriptors", now);
    return;
  }
  if (packet.bytes.empty()) {
    End(conn, "an empty message", now);
    return;
  }
  const auto message = DecodeClient(packet.bytes);
  if (!message.has_value()) {
    End(conn, message.error().reason, now);
    return;
  }
  Dispatch(conn, found->second, *message, now);
}

void Hub::FileChanged(const Address &address, double now) {
  configs_.FileEvent(address, now);
}

void Hub::Tick(double now) {
  std::vector<ConnId> late;
  for (const auto &[id, conn] : conns_) {
    if (!conn.hello && !conn.ended && conn.hello_due <= now) {
      late.push_back(id);
    }
  }
  for (const ConnId id : late) {
    End(id, "no hello within 5 seconds", now);
  }
  Deliver(configs_.Tick(now), now);
}

std::optional<std::span<const std::byte>> Hub::Front(ConnId conn) const {
  const auto found = conns_.find(conn);
  if (found == conns_.end() || found->second.out.Empty()) {
    return std::nullopt;
  }
  return found->second.out.Front();
}

void Hub::Pop(ConnId conn) {
  const auto found = conns_.find(conn);
  if (found != conns_.end() && !found->second.out.Empty()) {
    found->second.out.Pop();
  }
}

std::set<ConnId> Hub::TakeDirty() { return std::exchange(dirty_, {}); }

std::vector<ConnId> Hub::TakeEnded() { return std::exchange(ended_, {}); }

std::optional<double> Hub::NextDue() const {
  std::optional<double> due = configs_.NextDue();
  for (const auto &[id, conn] : conns_) {
    if (!conn.hello && !conn.ended &&
        (!due.has_value() || conn.hello_due < *due)) {
      due = conn.hello_due;
    }
  }
  return due;
}

}  // namespace solibre::config
