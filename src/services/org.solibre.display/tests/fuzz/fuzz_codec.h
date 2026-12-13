// What the six generated-decoder harnesses share (scene-workers Q2): the
// input's first byte says how many descriptors came with the rest of it, which
// is one packet. The decoder must give a message or a rejection; a rejection
// closes every descriptor; and what it accepts encodes back to the same bytes
// with the same number of descriptors, so the encoder never refuses what the
// decoder accepts.
#ifndef SOLIBRE_DISPLAY_TESTS_FUZZ_FUZZ_CODEC_H_
#define SOLIBRE_DISPLAY_TESTS_FUZZ_FUZZ_CODEC_H_

#include <fcntl.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <span>
#include <variant>
#include <vector>

#include "shared/transport.h"

namespace solibre::display {

/// The most descriptors a packet carries, as the transport reads them.
constexpr std::size_t kFuzzMostDescriptors = kMaxDescriptors;

/// A decoded message encoded again, through its borrowing struct when it has
/// descriptors.
template <typename Message>
std::optional<Outgoing> EncodeAgain(const Message &message) {
  auto packet = [&message] {
    if constexpr (requires { Borrow(message); }) {
      return Encode(Borrow(message));
    } else {
      return Encode(message);
    }
  }();
  if (!packet.has_value()) {
    return std::nullopt;
  }
  return std::move(*packet);
}

/// Whether `fd` is closed.
inline bool IsClosed(int fd) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return ::fcntl(fd, F_GETFD) == -1 && errno == EBADF;
}

/// Decodes the input's packet with `decode` and aborts on a broken promise.
template <typename Decoder>
void FuzzDecoder(const std::uint8_t *data, std::size_t size, Decoder decode) {
  const std::span<const std::uint8_t> input(data, size);
  if (input.empty()) {
    return;
  }
  const std::size_t count = input.front() % (kFuzzMostDescriptors + 1);
  std::array<int, kFuzzMostDescriptors> raw{};
  Incoming incoming;
  for (std::size_t i = 0; i < count; ++i) {
    raw.at(i) = ::dup(STDERR_FILENO);
    incoming.fds.emplace_back(raw.at(i));
  }
  const auto packet_bytes = std::as_bytes(input.subspan(1));
  const std::vector<std::byte> packet(packet_bytes.begin(), packet_bytes.end());
  incoming.bytes = packet;
  {
    const auto decoded = decode(std::move(incoming));
    if (decoded.has_value()) {
      const auto again = std::visit(
          [](const auto &message) { return EncodeAgain(message); }, *decoded);
      if (!again.has_value() || again->bytes != packet ||
          again->fds.size() != count) {
        std::abort();  // The encoder refused, or changed, what was accepted.
      }
    }
  }
  for (std::size_t i = 0; i < count; ++i) {
    if (!IsClosed(raw.at(i))) {
      std::abort();  // A descriptor was left open.
    }
  }
}

}  // namespace solibre::display

/// The harness's entry point over the decoder named: one macro, so that each of
/// the six harnesses is its two includes and the decoder it fuzzes.
// NOLINTNEXTLINE(cppcoreguidelines-macro-usage)
#define SOLIBRE_FUZZ_DECODER(decoder)                             \
  extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, \
                                        std::size_t size) {       \
    solibre::display::FuzzDecoder(data, size, decoder);           \
    return 0;                                                     \
  }

#endif  // SOLIBRE_DISPLAY_TESTS_FUZZ_FUZZ_CODEC_H_
