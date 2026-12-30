// Covers: scene-workers R26, R33
//
// The worker's buffers: sealed memfds the worker draws into, sent to the core
// only when asked, and closed when dropped.
#include "sys/buffers.h"

#include <fcntl.h>
#include <sys/socket.h>

#include <array>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <utility>
#include <variant>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "kit/unique_fd.h"
#include "protocol/worker.h"
#include "shared/sealed.h"
#include "shared/transport.h"
#include "sys/core_channel.h"

// The sizes are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

using solibre::display::Buffers;
using solibre::display::CoreChannel;
using solibre::kit::UniqueFd;
using solibre::testing::Expect;
namespace worker = solibre::display::protocol::worker;

// A buffers over one end of a socket pair, and the other end to read what it
// sends.
class Rig {
 public:
  Rig() : buffers_(channel_) {
    std::array<int, 2> fds{};
    Expect(::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0,
                        fds.data()) == 0);
    channel_.Use(UniqueFd(fds[0]));
    peer_.Reset(fds[1]);
    // fcntl is variadic in its C declaration.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
    ::fcntl(fds[1], F_SETFL, O_NONBLOCK);
  }

  Buffers &Get() { return buffers_; }

  // The next packet the core would read, decoded as a worker's `buffer`.
  worker::Buffer Next() {
    auto received = solibre::display::Receive(peer_.Get(), worker::kMaxSize);
    std::optional<solibre::display::Incoming> packet;
    if (received) {
      packet = *std::move(received);
    }
    Expect(packet.has_value());
    if (!packet) {
      return {};
    }
    auto message = worker::DecodeFromWorker(*std::move(packet));
    Expect(message.has_value());
    if (!message) {
      return {};
    }
    auto *buffer = std::get_if<worker::Buffer>(&*message);
    Expect(buffer != nullptr);
    return buffer == nullptr ? worker::Buffer{} : std::move(*buffer);
  }

  [[nodiscard]] bool Silent() const {
    auto received = solibre::display::Receive(peer_.Get(), worker::kMaxSize);
    return !received && received.error() == EAGAIN;
  }

 private:
  CoreChannel channel_;
  Buffers buffers_;
  UniqueFd peer_;
};

void TestABufferIsMadeWithItsTargetAndSentOnlyWhenAsked() {
  Rig rig;
  const auto id = rig.Get().Make(8, 4);
  Expect(id.has_value());
  Expect(rig.Silent());
  const auto *target = rig.Get().Target(*id);
  Expect(target != nullptr);
  Expect(target->width == 8 && target->height == 4 && target->stride == 8);
  Expect(target->pixels.size() == 32);
  rig.Get().Send(*id, 3);
  const worker::Buffer sent = rig.Next();
  Expect(sent.window == 3);
  Expect(sent.buffer == *id);
  Expect(sent.width == 8 && sent.height == 4 && sent.stride == 32);
  Expect(sent.pixels.bytes == 128);
  Expect(rig.Silent());
}

void TestWhatIsDrawnShowsInTheCoresMapping() {
  Rig rig;
  const auto id = rig.Get().Make(2, 2);
  Expect(id.has_value());
  const auto *target = rig.Get().Target(*id);
  Expect(target != nullptr);
  target->pixels[3] = 0xFF123456U;
  rig.Get().Send(*id, 1);
  const worker::Buffer sent = rig.Next();
  auto mapped = solibre::display::MapSealed(
      sent.pixels.fd.Get(), sent.pixels.bytes,
      solibre::display::Protection::kRead, solibre::display::kNoSeals);
  Expect(mapped.has_value());
  if (mapped) {
    std::uint32_t pixel = 0;
    const std::span<const std::byte> bytes(mapped->Data(), mapped->Size());
    std::memcpy(&pixel, bytes.subspan(12, sizeof pixel).data(), sizeof pixel);
    Expect(pixel == 0xFF123456U);
  }
}

void TestEachBufferHasItsOwnIdAndADroppedOneIsGone() {
  Rig rig;
  const auto first = rig.Get().Make(4, 4);
  const auto second = rig.Get().Make(4, 4);
  Expect(first.has_value() && second.has_value());
  Expect(*first != *second);
  Expect(*second > *first);
  Expect(rig.Get().Target(*first) != rig.Get().Target(*second));
  rig.Get().Drop(*first);
  Expect(rig.Get().Target(*first) == nullptr);
  Expect(rig.Get().Target(*second) != nullptr);
  // A dropped buffer is never sent, nor is one never made.
  rig.Get().Send(*first, 1);
  rig.Get().Send(999, 1);
  Expect(rig.Silent());
  rig.Get().Drop(*first);
}

void TestABufferTooBigForAMemfdIsTheErrno() {
  Rig rig;
  const auto id = rig.Get().Make(1 << 30, 1 << 30);
  Expect(!id.has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

int main() {
  TestABufferIsMadeWithItsTargetAndSentOnlyWhenAsked();
  TestWhatIsDrawnShowsInTheCoresMapping();
  TestEachBufferHasItsOwnIdAndADroppedOneIsGone();
  TestABufferTooBigForAMemfdIsTheErrno();
  return check_status();
}
