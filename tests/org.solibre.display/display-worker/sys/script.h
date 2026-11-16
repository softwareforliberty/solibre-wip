// A scripted core and app for the worker's system tests: the shipped theme
// and its fonts as the core would send them, and messages sent to and read
// from the worker's descriptors.
#ifndef TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_SCRIPT_H_
#define TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_SCRIPT_H_

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <unistd.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../expect.h"
#include "../../text/font_files.h"
#include "drawing/theme.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "shared/sealed.h"
#include "shared/transport.h"
#include "shared/unique_fd.h"

namespace solibre::display::testing {

// The sizes and the version are the protocol's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

/// The shipped theme's text, as the repository holds it.
inline std::string ShippedThemeText() {
  std::ifstream file("src/org.solibre.display/themes/solibre.kdl");
  return {std::istreambuf_iterator<char>(file),
          std::istreambuf_iterator<char>()};
}

/// A socket pair: `mine` is the worker's end, `peer` the test's, which never
/// blocks.
struct SocketPair {
  UniqueFd mine;
  UniqueFd peer;
};

inline SocketPair MakeSocketPair() {
  std::array<int, 2> fds{};
  Expect(::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, fds.data()) ==
         0);
  // fcntl is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  ::fcntl(fds[1], F_SETFL, O_NONBLOCK);
  return {UniqueFd(fds[0]), UniqueFd(fds[1])};
}

/// A memfd holding the bytes.
inline UniqueFd MemfdOf(const std::vector<std::uint8_t> &bytes) {
  UniqueFd fd(::memfd_create("script", MFD_CLOEXEC));
  Expect(fd.Valid());
  Expect(::write(fd.Get(), bytes.data(), bytes.size()) ==
         static_cast<ssize_t>(bytes.size()));
  return fd;
}

/// Encodes the message and sends it on the descriptor.
template <typename Message>
void SendTo(int fd, const Message &message) {
  auto packet = Encode(message);
  Expect(packet.has_value());
  if (packet) {
    Expect(solibre::display::Send(fd, *packet).has_value());
  }
}

/// Sends the bytes as one packet, as a peer that speaks no protocol does.
inline void SendBytes(int fd, const std::vector<std::uint8_t> &bytes) {
  Outgoing packet;
  for (const std::uint8_t byte : bytes) {
    packet.bytes.push_back(static_cast<std::byte>(byte));
  }
  Expect(solibre::display::Send(fd, packet).has_value());
}

/// The core's side of a worker's handshake on a channel: `hello`, `start`
/// with the session when the channel is the first, the shipped theme at the
/// scale (in 256ths) and its font files, which are the repository's.
inline void SendHandshake(int fd, bool first, std::uint32_t scale = 256,
                          std::uint32_t session = 3) {
  namespace worker = protocol::worker;
  SendTo(fd, worker::Hello{1, 1});
  if (first) {
    SendTo(fd, worker::Start{session});
  }
  const std::string text = ShippedThemeText();
  auto theme = LoadTheme(text);
  Expect(theme.has_value());
  if (!theme) {
    return;
  }
  const std::vector<FontRef> files = FontFiles(*theme);
  auto sealed = SealText(text);
  Expect(sealed.has_value());
  if (!sealed) {
    return;
  }
  worker::ThemeOut out;
  out.text = {.fd = sealed->Get(),
              .bytes = static_cast<std::uint32_t>(text.size())};
  out.scale = scale;
  out.fonts = static_cast<std::uint8_t>(files.size());
  SendTo(fd, out);
  for (const FontRef &ref : files) {
    const UniqueFd font = MemfdOf(ReadVendored(ref));
    SendTo(fd, worker::FontOut{font.Get()});
  }
}

/// The next message the worker sent the core on the descriptor, if any.
inline std::optional<protocol::worker::FromWorker> NextToCore(int fd) {
  auto received = solibre::display::Receive(fd, protocol::worker::kMaxSize);
  if (!received) {
    return std::nullopt;
  }
  std::optional<Incoming> packet = *std::move(received);
  if (!packet) {
    return std::nullopt;
  }
  auto message = protocol::worker::DecodeFromWorker(*std::move(packet));
  Expect(message.has_value());
  if (!message) {
    return std::nullopt;
  }
  return *std::move(message);
}

/// The next message the worker sent the app on the descriptor, if any.
inline std::optional<protocol::app::FromWorker> NextToApp(int fd) {
  auto received = solibre::display::Receive(fd, protocol::app::kMaxSize);
  if (!received) {
    return std::nullopt;
  }
  std::optional<Incoming> packet = *std::move(received);
  if (!packet) {
    return std::nullopt;
  }
  auto message = protocol::app::DecodeFromWorker(*std::move(packet));
  Expect(message.has_value());
  if (!message) {
    return std::nullopt;
  }
  return *std::move(message);
}

/// Whether the worker's message is of the type.
template <typename Type, typename Variant>
bool Is(const std::optional<Variant> &message) {
  return message && std::holds_alternative<Type>(*message);
}

// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

}  // namespace solibre::display::testing

#endif  // TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_SCRIPT_H_
