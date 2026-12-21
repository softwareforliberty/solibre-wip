// The pinned-places messages as core types. The one place the generated
// codec's structs become the core's (pin_list.h's) and back, so nothing else
// names the codec. A message that does not decode is an error value, never
// an exception.
#ifndef SOLIBRE_PINNED_PLACES_CORE_WIRE_H_
#define SOLIBRE_PINNED_PLACES_CORE_WIRE_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <variant>
#include <vector>

#include "core/pin_list.h"
#include "core/pin_types.h"

namespace solibre::pinned_places {

/// Why a packet is not a message the receiver takes.
struct WireError {
  std::string problem;
};

/// One packet, as the codec gives or takes it.
using Packet = std::vector<std::byte>;

/// `welcome`: the version agreed and the list.
struct Welcome {
  std::uint16_t version = 0;
  List list;
};

/// `done` when `refused` is empty, else `refused <refusal>`; each carries the
/// list as it then is.
struct Answer {
  std::optional<Refusal> refused;
  List list;
};

/// `refused unsupported-version`.
struct VersionRefused {};

/// `changed`.
struct Changed {
  List list;
};

/// What a client reads from the service.
using ServiceEvent = std::variant<Welcome, Answer, VersionRefused, Changed>;

/// `hello`: the lowest and highest versions the client speaks.
struct Hello {
  std::uint16_t low = 0;
  std::uint16_t high = 0;
};

/// What the service reads from a client.
using ClientEvent = std::variant<Hello, Request>;

/// Reads a packet from the service; `had_control` is true when descriptors or
/// other control data came with it, which no message of this protocol has.
[[nodiscard]] std::expected<ServiceEvent, WireError> DecodeService(
    std::span<const std::byte> bytes, bool had_control);

/// Reads a packet from a client, as `DecodeService` does.
[[nodiscard]] std::expected<ClientEvent, WireError> DecodeClient(
    std::span<const std::byte> bytes, bool had_control);

/// The client's `hello`: versions 1 to 1.
[[nodiscard]] Packet EncodeHello();

/// The client's `hello` with the versions it names, for tests of a service.
[[nodiscard]] Packet EncodeHello(const Hello &hello);

/// The client's request.
[[nodiscard]] Packet EncodeRequest(const Request &request);

/// The service's `welcome`.
[[nodiscard]] Packet EncodeWelcome(std::uint16_t version, const List &list);

/// The service's answer to a request.
[[nodiscard]] Packet EncodeAnswer(const Answer &answer);

/// The service's `changed`.
[[nodiscard]] Packet EncodeChanged(const List &list);

/// The service's `refused unsupported-version`.
[[nodiscard]] Packet EncodeVersionRefused();

}  // namespace solibre::pinned_places

#endif  // SOLIBRE_PINNED_PLACES_CORE_WIRE_H_
