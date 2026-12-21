#include "core/wire.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "core/pin_list.h"
#include "core/pin_types.h"
#include "protocol/pins.h"

namespace solibre::pinned_places {

namespace {

namespace codec = protocol::pins;

// The versions this build speaks, which are the one.
constexpr std::uint16_t kVersion = 1;

// A packet the codec would decode: its bytes, no descriptors, and a note of
// whether other control data came with it, which the codec refuses.
codec::Incoming Incoming(std::span<const std::byte> bytes, bool had_control) {
  codec::Incoming incoming;
  incoming.bytes.assign(bytes.begin(), bytes.end());
  incoming.other_control = had_control;
  return incoming;
}

std::vector<codec::Place> Places(const List &list) {
  std::vector<codec::Place> places;
  places.reserve(list.size());
  for (const std::string &path : list) {
    places.push_back(codec::Place{.path = path});
  }
  return places;
}

List ListOf(const std::vector<codec::Place> &places) {
  List list;
  list.reserve(places.size());
  for (const codec::Place &place : places) {
    list.push_back(place.path);
  }
  return list;
}

// The bytes of a message the codec encodes. A message that breaks the codec's
// limits gives no packet; `Apply` has ruled that out before any request is
// encoded, and the lists the service encodes keep the list's rules.
Packet BytesOf(const std::expected<codec::Outgoing, codec::EncodeError> &out) {
  return out ? out->bytes : Packet{};
}

std::unexpected<WireError> Failed(const codec::DecodeError &error) {
  return std::unexpected(WireError{.problem = error.problem});
}

Refusal RefusalOf(codec::Refusal why) {
  return why == codec::Refusal::kFull ? Refusal::kFull : Refusal::kInvalidPath;
}

codec::Refusal WireRefusal(Refusal why) {
  return why == Refusal::kFull ? codec::Refusal::kFull
                               : codec::Refusal::kInvalidPath;
}

// What each message the service sends becomes for a client.
ServiceEvent EventOf(const codec::Welcome &message) {
  return Welcome{.version = message.version, .list = ListOf(message.places)};
}

ServiceEvent EventOf(const codec::Done &message) {
  return Answer{.refused = std::nullopt, .list = ListOf(message.places)};
}

ServiceEvent EventOf(const codec::Refused &message) {
  if (message.why == codec::Refusal::kUnsupportedVersion) {
    return VersionRefused{};
  }
  return Answer{.refused = RefusalOf(message.why),
                .list = ListOf(message.places)};
}

ServiceEvent EventOf(const codec::Changed &message) {
  return Changed{.list = ListOf(message.places)};
}

}  // namespace

std::expected<ServiceEvent, WireError> DecodeService(
    std::span<const std::byte> bytes, bool had_control) {
  auto decoded = codec::DecodeFromService(Incoming(bytes, had_control));
  if (!decoded) {
    return Failed(decoded.error());
  }
  return std::visit(
      [](auto &&message) -> std::expected<ServiceEvent, WireError> {
        using Message = std::remove_cvref_t<decltype(message)>;
        if constexpr (std::is_same_v<Message, codec::Hello>) {
          // Only a client opens a conversation.
          return std::unexpected(WireError{.problem = "hello from service"});
        } else {
          return EventOf(message);
        }
      },
      *std::move(decoded));
}

std::expected<ClientEvent, WireError> DecodeClient(
    std::span<const std::byte> bytes, bool had_control) {
  auto decoded = codec::DecodeFromClient(Incoming(bytes, had_control));
  if (!decoded) {
    return Failed(decoded.error());
  }
  return std::visit(
      [](auto &&message) -> ClientEvent {
        using Message = std::remove_cvref_t<decltype(message)>;
        if constexpr (std::is_same_v<Message, codec::Hello>) {
          return Hello{.low = message.min_version, .high = message.max_version};
        } else if constexpr (std::is_same_v<Message, codec::Pin>) {
          return Request{PinRequest{std::move(message.path)}};
        } else if constexpr (std::is_same_v<Message, codec::Unpin>) {
          return Request{UnpinRequest{std::move(message.path)}};
        } else if constexpr (std::is_same_v<Message, codec::Follow>) {
          return Request{
              FollowRequest{std::move(message.from), std::move(message.to)}};
        } else {
          return Request{DropRequest{std::move(message.path)}};
        }
      },
      *std::move(decoded));
}

Packet EncodeHello() {
  return EncodeHello(Hello{.low = kVersion, .high = kVersion});
}

Packet EncodeHello(const Hello &hello) {
  return BytesOf(codec::Encode(
      codec::Hello{.min_version = hello.low, .max_version = hello.high}));
}

Packet EncodeRequest(const Request &request) {
  return std::visit(
      [](const auto &concrete) -> Packet {
        using Concrete = std::remove_cvref_t<decltype(concrete)>;
        if constexpr (std::is_same_v<Concrete, PinRequest>) {
          return BytesOf(codec::Encode(codec::Pin{.path = concrete.path}));
        } else if constexpr (std::is_same_v<Concrete, UnpinRequest>) {
          return BytesOf(codec::Encode(codec::Unpin{.path = concrete.path}));
        } else if constexpr (std::is_same_v<Concrete, FollowRequest>) {
          return BytesOf(codec::Encode(
              codec::Follow{.from = concrete.from, .to = concrete.to}));
        } else {
          return BytesOf(codec::Encode(codec::Drop{.path = concrete.path}));
        }
      },
      request);
}

Packet EncodeWelcome(std::uint16_t version, const List &list) {
  return BytesOf(codec::Encode(
      codec::Welcome{.version = version, .places = Places(list)}));
}

Packet EncodeAnswer(const Answer &answer) {
  if (!answer.refused) {
    return BytesOf(codec::Encode(codec::Done{.places = Places(answer.list)}));
  }
  return BytesOf(codec::Encode(codec::Refused{
      .why = WireRefusal(*answer.refused), .places = Places(answer.list)}));
}

Packet EncodeChanged(const List &list) {
  return BytesOf(codec::Encode(codec::Changed{.places = Places(list)}));
}

Packet EncodeVersionRefused() {
  return BytesOf(codec::Encode(codec::Refused{
      .why = codec::Refusal::kUnsupportedVersion, .places = {}}));
}

}  // namespace solibre::pinned_places
