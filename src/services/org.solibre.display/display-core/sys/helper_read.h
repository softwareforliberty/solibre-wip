// What both of the core's helper clients read the same way (R15, R16, R19):
// the `hello` check, a read that waits a bound, and the drain that reads every
// packet that waits. Templates over an interface's generated codec, which an
// `Iface` struct names, so neither client repeats them.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_HELPER_READ_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_HELPER_READ_H_

#include <cerrno>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include "protocol/devices.h"
#include "protocol/processes.h"
#include "shared/transport.h"
#include "sys/helper_link.h"

namespace solibre::display {

/// The `devices` interface's codec, as `Greet`, `ReadFrom` and `DrainFrom`
/// take it.
struct DevicesInterface {
  using Hello = protocol::devices::Hello;
  using FromHelper = protocol::devices::FromHelper;
  static constexpr std::size_t kMaxSize = protocol::devices::kMaxSize;

  static std::expected<FromHelper, DecodeError> Decode(Incoming &&incoming) {
    return protocol::devices::DecodeFromHelper(std::move(incoming));
  }
  static bool Agrees(const Hello &hello) {
    return protocol::devices::Agree(hello).has_value();
  }
  /// The core's own `hello`.
  static std::expected<Outgoing, EncodeError> OurHello() {
    return protocol::devices::Encode(
        Hello{.min_version = protocol::devices::kMinVersion,
              .max_version = protocol::devices::kMaxVersion});
  }
};

/// The `processes` interface's codec.
struct ProcessesInterface {
  using Hello = protocol::processes::Hello;
  using FromHelper = protocol::processes::FromHelper;
  static constexpr std::size_t kMaxSize = protocol::processes::kMaxSize;

  static std::expected<FromHelper, DecodeError> Decode(Incoming &&incoming) {
    return protocol::processes::DecodeFromHelper(std::move(incoming));
  }
  static bool Agrees(const Hello &hello) {
    return protocol::processes::Agree(hello).has_value();
  }
  static std::expected<Outgoing, EncodeError> OurHello() {
    return protocol::processes::Encode(
        Hello{.min_version = protocol::processes::kMinVersion,
              .max_version = protocol::processes::kMaxVersion});
  }
};

template <typename Iface>
concept HelperInterface =
    requires(Incoming incoming, const Iface::Hello &hello) {
      { Iface::kMaxSize } -> std::convertible_to<std::size_t>;
      { Iface::Decode(std::move(incoming)) };
      { Iface::Agrees(hello) } -> std::same_as<bool>;
      { Iface::OurHello() };
    };

/// Why a read gave no message. `error` is `ETIMEDOUT` when none came within
/// the bound, `ECONNRESET` when the connection ended, and `EPROTO` when the
/// decoder rejected the packet, `problem` saying why.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the clients turn into their change.
struct ReadFailure {
  int error = 0;
  std::string problem;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The next message, waiting up to `within` for it.
template <HelperInterface Iface>
[[nodiscard]] std::expected<typename Iface::FromHelper, ReadFailure> ReadFrom(
    const HelperLink &link, std::chrono::milliseconds within) {
  auto received = link.ReceiveWithin(Iface::kMaxSize, within);
  if (!received) {
    return std::unexpected(ReadFailure{
        received.error() == ETIMEDOUT ? ETIMEDOUT : ECONNRESET, {}});
  }
  std::optional<Incoming> packet = *std::move(received);
  if (!packet) {
    return std::unexpected(ReadFailure{.error = ECONNRESET, .problem = {}});
  }
  auto message = Iface::Decode(*std::move(packet));
  if (!message) {
    return std::unexpected(ReadFailure{EPROTO, message.error().problem});
  }
  return *std::move(message);
}

/// R15's greeting, which the helper begins: its `hello` must arrive within
/// `within` and agree on a version, and the core answers with its own.
/// `ETIMEDOUT` for a `hello` that does not arrive in time, `ECONNRESET` for a
/// connection that ended first, `EPROTO` for a first message that is not a
/// `hello` or has no version in common.
template <HelperInterface Iface>
[[nodiscard]] std::expected<void, int> Greet(const HelperLink &link,
                                             std::chrono::milliseconds within) {
  const auto message = ReadFrom<Iface>(link, within);
  if (!message) {
    return std::unexpected(message.error().error);
  }
  const auto *hello = std::get_if<typename Iface::Hello>(&*message);
  if (hello == nullptr || !Iface::Agrees(*hello)) {
    return std::unexpected(EPROTO);
  }
  const auto ours = Iface::OurHello();
  if (!ours || !link.Send(*ours)) {
    return std::unexpected(ECONNRESET);
  }
  return {};
}

/// Reads every packet that waits, never waiting for more, and calls
/// `handle(std::expected<FromHelper, DecodeError>)` for each, which returns
/// false to stop. The end of the connection is the end-of-file, or a reset:
/// a `SOCK_SEQPACKET` socket reports a reset before the packets still queued,
/// which are read behind it (S11). Gives whether the end was found.
template <HelperInterface Iface, typename Handler>
[[nodiscard]] bool DrainFrom(const HelperLink &link, Handler handle) {
  bool ended = false;
  while (true) {
    auto received = link.ReceiveQueued(Iface::kMaxSize);
    if (!received) {
      if (received.error() == EAGAIN) {
        return ended;
      }
      if (received.error() != EINTR) {
        ended = true;
      }
      if (received.error() == ECONNRESET || received.error() == EINTR) {
        continue;
      }
      return ended;
    }
    std::optional<Incoming> packet = *std::move(received);
    if (!packet) {
      return true;
    }
    if (!handle(Iface::Decode(*std::move(packet)))) {
      return ended;
    }
  }
}

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_HELPER_READ_H_
