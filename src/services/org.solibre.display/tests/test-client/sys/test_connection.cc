// Covers: scene-workers R49
//
// The test client's connection over real sockets: connecting to a socket
// that is there and one that isn't, sending to a worker that reads and one
// that has gone, and the messages that arrive.
#include "sys/connection.h"

#include <sys/socket.h>

#include <cerrno>
#include <cstddef>
#include <optional>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../socket_ends.h"
#include "../../syscall_faults.h"
#include "kit/unique_fd.h"
#include "protocol/app.h"
#include "shared/transport.h"

// The sizes are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

using solibre::display::NextMessage;
using solibre::display::Outgoing;
using solibre::display::SendPacket;
using solibre::display::testing::Call;
using solibre::display::testing::Ends;
using solibre::display::testing::MakeEnds;
using solibre::display::testing::SyscallFaults;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;

Outgoing Encoded(const app::Close &message) {
  auto packet = Encode(message);
  Expect(packet.has_value());
  return packet ? *std::move(packet) : Outgoing{};
}

void TestAMessageOfTheWorkerIsDecodedAndANonMessageIsAProblem() {
  const Ends pair = MakeEnds();
  Expect(SendPacket(pair.worker.Get(), Encoded(app::Close{4})));
  const auto message = NextMessage(pair.client.Get());
  Expect(message.has_value());
  if (message) {
    const std::optional<app::FromWorker> &first = message.value();
    Expect(first.has_value() && std::holds_alternative<app::Close>(*first));
  }
  Outgoing garbage;
  garbage.bytes.assign(1, static_cast<std::byte>(0xFF));
  Expect(SendPacket(pair.worker.Get(), garbage));
  const auto bad = NextMessage(pair.client.Get());
  Expect(!bad.has_value());
}

// Whether the next message is the worker's `close` of 4 after the calls that
// the script gives results for, and how many times the wait was made.
bool MessageAfter(
    Call call, const std::vector<solibre::display::testing::FaultStep> &steps,
    int *calls = nullptr) {
  const Ends pair = MakeEnds();
  Expect(SendPacket(pair.worker.Get(), Encoded(app::Close{4})));
  SyscallFaults::Script(call, pair.client.Get(), steps);
  const auto message = NextMessage(pair.client.Get());
  if (calls != nullptr) {
    *calls = SyscallFaults::Calls(call);
  }
  if (!message) {
    return false;
  }
  const std::optional<app::FromWorker> &first = message.value();
  return first.has_value() && std::holds_alternative<app::Close>(*first);
}

void TestAReceiveThatIsInterruptedOrFindsNothingIsMadeAgain() {
  Expect(MessageAfter(Call::kRecvmsg, {{.result = -1, .error = EINTR}}));
  Expect(MessageAfter(Call::kRecvmsg, {{.result = -1, .error = EAGAIN}}));
  Expect(MessageAfter(Call::kRecvmsg, {{.result = -1, .error = EINTR},
                                       {.result = -1, .error = EAGAIN}}));
}

void TestAReceiveThatFailsIsTheEndOfTheConnection() {
  const Ends pair = MakeEnds();
  Expect(SendPacket(pair.worker.Get(), Encoded(app::Close{4})));
  SyscallFaults::Script(Call::kRecvmsg, pair.client.Get(),
                        {{.result = -1, .error = ECONNRESET}});
  const auto ended = NextMessage(pair.client.Get());
  Expect(ended.has_value() && !ended->has_value());
}

void TestAWaitThatIsInterruptedIsMadeAgain() {
  int plain = 0;
  int interrupted = 0;
  Expect(MessageAfter(Call::kPoll, {}, &plain));
  Expect(MessageAfter(Call::kPoll, {{.result = -1, .error = EINTR}},
                      &interrupted));
  Expect(interrupted == plain + 1);
}

void TestAConnectionThatEndedIsNoMessage() {
  Ends pair = MakeEnds();
  pair.worker.Reset();
  const auto ended = NextMessage(pair.client.Get());
  Expect(ended.has_value() && !ended->has_value());
}

void TestASendToAWorkerThatHasGoneIsFalse() {
  Ends pair = MakeEnds();
  pair.worker.Reset();
  Expect(!SendPacket(pair.client.Get(), Encoded(app::Close{1})));
}

void TestASendToAFullQueueWaitsUntilTheWorkerReads() {
  const Ends pair = MakeEnds();
  const int small = 4096;
  ::setsockopt(pair.client.Get(), SOL_SOCKET, SO_SNDBUF, &small, sizeof small);
  int queued = 0;
  while (solibre::display::Send(pair.client.Get(), Encoded(app::Close{1}))) {
    ++queued;
  }
  const int peer = pair.worker.Get();
  std::thread reader([peer, queued] {
    for (int i = 0; i <= queued; ++i) {
      const auto received = solibre::display::Receive(peer, 4096);
      Expect(received.has_value());
    }
  });
  Expect(SendPacket(pair.client.Get(), Encoded(app::Close{2})));
  reader.join();
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

int main() {
  TestAMessageOfTheWorkerIsDecodedAndANonMessageIsAProblem();
  TestAReceiveThatIsInterruptedOrFindsNothingIsMadeAgain();
  TestAReceiveThatFailsIsTheEndOfTheConnection();
  TestAWaitThatIsInterruptedIsMadeAgain();
  TestAConnectionThatEndedIsNoMessage();
  TestASendToAWorkerThatHasGoneIsFalse();
  TestASendToAFullQueueWaitsUntilTheWorkerReads();
  return check_status();
}
