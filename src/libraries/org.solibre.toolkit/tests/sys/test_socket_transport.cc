// Covers: toolkit-demo R55, R3, text-editor R10
//
// The toolkit's sending over a real socket pair: a message arrives as one
// packet the worker decodes, a surface's pixels travel by their descriptor, a
// message the encoder refuses and a connection that has gone are failures, and
// a full socket makes the sender wait until the worker reads.
#include "sys/socket_transport.h"

#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <chrono>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <variant>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support.h"
#include "core/ports.h"
#include "kit/unique_fd.h"
#include "protocol/app.h"
#include "shared/sealed.h"
#include "shared/transport.h"
#include "socket_ends.h"

// The sizes are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::display::Incoming;
using solibre::display::Receive;
using solibre::testing::Expect;
using solibre::toolkit::detail::Message;
using solibre::toolkit::detail::SocketTransport;
using solibre::toolkit::testing::Ends;
using solibre::toolkit::testing::FakePixels;
using solibre::toolkit::testing::MakeEnds;

// The next packet the worker's end holds, decoded as a message of the app.
std::optional<app::FromApp> NextFromApp(int worker_end) {
  auto packet = Receive(worker_end, app::kMaxSize, MSG_DONTWAIT);
  if (!packet) {
    return std::nullopt;
  }
  std::optional<Incoming> incoming = *std::move(packet);
  if (!incoming) {
    return std::nullopt;
  }
  auto message = app::DecodeFromApp(*std::move(incoming));
  if (!message) {
    return std::nullopt;
  }
  return *std::move(message);
}

// The packet that has arrived at the worker's end, a failed check and none when
// it has not.
std::optional<Incoming> TheArrivedPacket(const Ends &ends) {
  auto packet = Receive(ends.worker_end.Get(), app::kMaxSize, MSG_DONTWAIT);
  Expect(packet.has_value());
  if (!packet) {
    return std::nullopt;
  }
  std::optional<Incoming> incoming = *std::move(packet);
  Expect(incoming.has_value());
  return incoming;
}

// The packet that has arrived at the worker's end, which has to carry one
// descriptor.
std::optional<Incoming> TheArrivedPacketWithOneDescriptor(const Ends &ends) {
  auto incoming = TheArrivedPacket(ends);
  Expect(incoming.has_value() && incoming->fds.size() == 1);
  return incoming;
}

void TestAMessageArrivesAsOnePacketTheWorkerDecodes() {
  const Ends ends = MakeEnds();
  SocketTransport transport(ends.app_end.Get());

  Expect(transport.Send(Message{app::Pong{7}}, nullptr));
  const auto message = NextFromApp(ends.worker_end.Get());
  Expect(message.has_value());
  Expect(message && std::holds_alternative<app::Pong>(*message));
  Expect(message && std::get<app::Pong>(*message).serial == 7);
  Expect(!NextFromApp(ends.worker_end.Get()).has_value());
}

void TestASurfaceCarriesItsSealedPixelsByDescriptor() {
  const Ends ends = MakeEnds();
  SocketTransport transport(ends.app_end.Get());
  auto sealed = solibre::display::MakeSealed(64);
  Expect(sealed.has_value());
  const FakePixels pixels(sealed->fd.Get());
  app::SetSurfaceOut surface;
  surface.window = 1;
  surface.node = 2;
  surface.pixels = {.fd = -1, .bytes = 64};
  surface.pixel_width = 4;
  surface.pixel_height = 4;
  surface.stride = 16;

  Expect(transport.Send(Message{surface}, &pixels));
  auto incoming = TheArrivedPacketWithOneDescriptor(ends);
  if (!incoming) {
    return;
  }
  auto message = app::DecodeFromApp(*std::move(incoming));
  Expect(message.has_value());
  const auto *set = message ? std::get_if<app::SetSurface>(&*message) : nullptr;
  Expect(set != nullptr);
  Expect(set != nullptr && set->node == 2 && set->pixels.bytes == 64);
  Expect(set != nullptr && set->pixels.fd.Valid());
}

// Covers: canvas-slider R26: a surface sent without its pixels goes with no
// descriptor.
void TestASurfaceWithoutPixelsCarriesNoDescriptor() {
  const Ends ends = MakeEnds();
  SocketTransport transport(ends.app_end.Get());
  app::SetSurfaceOut surface;
  surface.window = 1;
  surface.node = 2;
  surface.pixel_width = 4;
  surface.pixel_height = 4;
  surface.stride = 16;

  Expect(transport.Send(Message{surface}, nullptr));

  const auto message = NextFromApp(ends.worker_end.Get());
  const auto *set = message ? std::get_if<app::SetSurface>(&*message) : nullptr;
  Expect(set != nullptr && set->pixels.bytes == 0 && !set->pixels.fd.Valid());
}

void TestAnAreaTextCarriesItsSealedMemoryByDescriptor() {
  const Ends ends = MakeEnds();
  SocketTransport transport(ends.app_end.Get());
  auto sealed = solibre::display::MakeSealed(64);
  Expect(sealed.has_value());
  const FakePixels memory(sealed->fd.Get());
  app::SetAreaTextOut set;
  set.window = 1;
  set.node = 2;
  set.serial = 5;
  set.text = {.fd = -1, .bytes = 64};

  Expect(transport.Send(Message{set}, &memory));
  auto incoming = TheArrivedPacketWithOneDescriptor(ends);
  if (!incoming) {
    return;
  }
  auto message = app::DecodeFromApp(*std::move(incoming));
  const auto *got =
      message ? std::get_if<app::SetAreaText>(&*message) : nullptr;
  Expect(got != nullptr);
  Expect(got != nullptr && got->serial == 5 && got->text.bytes == 64);
  Expect(got != nullptr && got->text.fd.Valid());
}

void TestAnEmptyAreaTextCarriesNoDescriptor() {
  const Ends ends = MakeEnds();
  SocketTransport transport(ends.app_end.Get());
  app::SetAreaTextOut set;
  set.window = 1;
  set.node = 2;

  Expect(transport.Send(Message{set}, nullptr));
  auto incoming = TheArrivedPacket(ends);
  if (!incoming) {
    return;
  }
  Expect(incoming->fds.empty());
  auto message = app::DecodeFromApp(*std::move(incoming));
  const auto *got =
      message ? std::get_if<app::SetAreaText>(&*message) : nullptr;
  Expect(got != nullptr && got->text.bytes == 0 && !got->text.fd.Valid());
}

void TestAMessageTheEncoderRefusesIsNotSent() {
  const Ends ends = MakeEnds();
  SocketTransport transport(ends.app_end.Get());
  app::SetText text;
  text.text = std::string(5000, 'x');

  Expect(!transport.Send(Message{text}, nullptr));
  Expect(!NextFromApp(ends.worker_end.Get()).has_value());
  Expect(transport.Failure().starts_with("cannot encode a message: "));
}

void TestAConnectionThatHasGoneFailsTheSend() {
  Ends ends = MakeEnds();
  SocketTransport transport(ends.app_end.Get());
  ends.worker_end.Reset();

  Expect(transport.Failure().empty());
  Expect(!transport.Send(Message{app::Pong{1}}, nullptr));
  Expect(transport.Failure().starts_with("cannot send: errno "));
}

void TestAFullSocketMakesTheSenderWaitUntilTheWorkerReads() {
  // A sender that waits forever is a failure, not a hang.
  ::alarm(20);
  const Ends ends = MakeEnds();
  const int small = 1;
  Expect(::setsockopt(ends.app_end.Get(), SOL_SOCKET, SO_SNDBUF, &small,
                      sizeof small) == 0);
  SocketTransport transport(ends.app_end.Get());
  auto packet = app::Encode(app::Pong{1});
  Expect(packet.has_value());
  if (!packet) {
    return;
  }
  int queued = 0;
  while (solibre::display::Send(ends.app_end.Get(), *packet).has_value()) {
    ++queued;
  }
  Expect(queued > 0);

  std::atomic<bool> sent = false;
  bool result = false;
  std::thread sender([&] {
    result = transport.Send(Message{app::Pong{2}}, nullptr);
    sent = true;
  });
  std::this_thread::sleep_for(std::chrono::milliseconds{150});
  Expect(!sent);
  // The socket is writable again once the worker has read enough of what it
  // holds, which is not at the first packet.
  bool read_one = false;
  while (!sent) {
    read_one = NextFromApp(ends.worker_end.Get()).has_value() || read_one;
    std::this_thread::sleep_for(std::chrono::milliseconds{5});
  }
  Expect(read_one);
  sender.join();
  Expect(sent);
  Expect(result);
  ::alarm(0);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

int main() {
  TestAMessageArrivesAsOnePacketTheWorkerDecodes();
  TestASurfaceCarriesItsSealedPixelsByDescriptor();
  TestASurfaceWithoutPixelsCarriesNoDescriptor();
  TestAnAreaTextCarriesItsSealedMemoryByDescriptor();
  TestAnEmptyAreaTextCarriesNoDescriptor();
  TestAMessageTheEncoderRefusesIsNotSent();
  TestAConnectionThatHasGoneFailsTheSend();
  TestAFullSocketMakesTheSenderWaitUntilTheWorkerReads();
  return check_status();
}
