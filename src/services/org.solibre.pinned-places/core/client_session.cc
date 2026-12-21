#include "core/client_session.h"

#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "core/backoff.h"
#include "core/pin_list.h"
#include "core/pin_types.h"
#include "core/wire.h"

namespace solibre::pinned_places {

namespace {

// The one protocol version this client speaks.
constexpr std::uint16_t kVersion = 1;

constexpr std::string_view kUnreachable =
    "cannot reach the pinned-places service; keeping the pinned folders in "
    "memory\n";

}  // namespace

ClientSession::ClientSession(std::string_view lead)
    : lead_(lead), backoff_(kReconnectFirstMs, kReconnectCapMs) {}

std::expected<bool, Refusal> ClientSession::Request(
    const pinned_places::Request &request, double /*now_ms*/) {
  List next = shown_;
  const auto changed = Apply(request, next);
  if (!changed) {
    return std::unexpected(changed.error());
  }
  unanswered_.push_back(request);
  Show(true);
  if (welcomed_) {
    Send(EncodeRequest(request));
  }
  return *changed;
}

void ClientSession::Connected(double /*now_ms*/) {
  connected_ = true;
  welcomed_ = false;
  Send(EncodeHello());
}

bool ClientSession::Received(const ServiceEvent &event, double now_ms) {
  const bool fits = std::visit(
      [this](const auto &message) { return Accept(message); }, event);
  if (!fits) {
    Lost(now_ms, Loss::kBadMessage);
    return false;
  }
  Show(false);
  return true;
}

bool ClientSession::Accept(const Welcome &welcome) {
  if (!connected_ || welcomed_ || welcome.version != kVersion) {
    return false;
  }
  base_ = welcome.list;
  welcomed_ = true;
  backoff_.Reset();
  for (const pinned_places::Request &request : unanswered_) {
    Send(EncodeRequest(request));
  }
  return true;
}

bool ClientSession::Accept(const Answer &answer) {
  if (!welcomed_ || unanswered_.empty()) {
    return false;
  }
  unanswered_.pop_front();
  base_ = answer.list;
  return true;
}

bool ClientSession::Accept(const Changed &changed) {
  if (!welcomed_) {
    return false;
  }
  base_ = changed.list;
  return true;
}

// The service ends the connection after this, and a client that speaks only
// version 1 has no other to try. A member so the visit calls it as the others.
// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
bool ClientSession::Accept(const VersionRefused & /*refused*/) { return false; }

void ClientSession::Lost(double now_ms, Loss loss) {
  connected_ = false;
  welcomed_ = false;
  sends_.clear();
  next_connect_ms_ = now_ms + backoff_.Next();
  if (loss == Loss::kUnreachable && !line_given_) {
    line_given_ = true;
    line_ = lead_ + std::string(kUnreachable);
  }
}

std::vector<Packet> ClientSession::TakeSends() {
  return std::exchange(sends_, {});
}

std::optional<List> ClientSession::TakeChange() {
  return std::exchange(change_, std::nullopt);
}

std::optional<std::string> ClientSession::TakeLine() {
  return std::exchange(line_, std::nullopt);
}

bool ClientSession::WantsConnect(double now_ms) const {
  return !connected_ && now_ms >= next_connect_ms_;
}

std::optional<double> ClientSession::Due() const {
  if (connected_) {
    return std::nullopt;
  }
  return next_connect_ms_;
}

bool ClientSession::Synced() const { return welcomed_ && unanswered_.empty(); }

// Works out `Pinned()` anew: the base with each unanswered request applied in
// order. A change is `other` unless the session's own request made it.
void ClientSession::Show(bool own_change) {
  shown_ = base_;
  for (const pinned_places::Request &request : unanswered_) {
    [[maybe_unused]] const auto applied = Apply(request, shown_);
  }
  if (own_change) {
    reported_ = shown_;
    if (change_.has_value()) {
      change_ = shown_;
    }
  } else if (shown_ != reported_) {
    reported_ = shown_;
    change_ = shown_;
  }
}

void ClientSession::Send(const Packet &packet) { sends_.push_back(packet); }

}  // namespace solibre::pinned_places
