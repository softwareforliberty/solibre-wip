// What the tests of a helper's service do with packets: the packet the core
// would send, as the service receives it, and what the core reads of a
// packet the service sends, over a socket pair as it travels.
#ifndef SOLIBRE_DISPLAY_TESTS_SERVICE_PACKETS_H_
#define SOLIBRE_DISPLAY_TESTS_SERVICE_PACKETS_H_

#include <sys/socket.h>

#include <array>
#include <cstddef>
#include <expected>
#include <optional>
#include <utility>

#include "../support/cxx/expect.h"
#include "kit/unique_fd.h"
#include "shared/transport.h"
#include "socket_io.h"

namespace solibre::display::testing {

/// The most a test reads of one packet.
inline constexpr std::size_t kLargestPacket = 512;

/// The packet `encoded` holds, as the service receives it; the encoding must
/// have succeeded.
inline Incoming IncomingFrom(
    const std::expected<Outgoing, EncodeError> &encoded) {
  solibre::testing::Expect(encoded.has_value());
  Incoming incoming;
  if (encoded) {
    incoming.bytes = encoded->bytes;
  }
  return incoming;
}

/// A packet no decoder accepts, as the service receives it.
inline Incoming GarbageReceived() {
  constexpr unsigned char kNoDecoderTakesIt = 0xff;
  Incoming garbage;
  garbage.bytes = {static_cast<std::byte>(kNoDecoderTakesIt)};
  return garbage;
}

/// The packet `sent`, as the core receives it over a socket pair; nothing
/// when none arrives.
inline std::optional<Incoming> ReceivedByTheCore(const Outgoing &sent) {
  std::array<int, 2> pair{};
  solibre::testing::Expect(::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC,
                                        0, pair.data()) == 0);
  const kit::UniqueFd helper(pair[0]);
  const kit::UniqueFd core(pair[1]);
  solibre::testing::Expect(Send(helper.Get(), sent).has_value());
  auto received = ReceivePacket(core.Get(), kLargestPacket);
  solibre::testing::Expect(received.has_value());
  return received;
}

/// What the core reads of `sent` with `decode`, the interface's decoder of
/// what a helper sends.
template <typename Decode>
auto ReadAs(const Outgoing &sent,
            Decode decode) -> decltype(decode(std::declval<Incoming>())) {
  auto received = ReceivedByTheCore(sent);
  if (!received) {
    return std::unexpected(DecodeError{"nothing"});
  }
  return decode(*std::move(received));
}

}  // namespace solibre::display::testing

#endif  // SOLIBRE_DISPLAY_TESTS_SERVICE_PACKETS_H_
