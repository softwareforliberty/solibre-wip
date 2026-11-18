// Covers: scene-workers R49, R50
//
// The test client's loop over a socket pair: what it answers, and the status
// it ends with for a worker that goes, a worker that is wrong, and a window
// that is closed.
#include "sys/serve.h"

#include <sys/socket.h>

#include <array>
#include <cstddef>
#include <string>

#include "../../../support/check.h"
#include "../../expect.h"
#include "../../standard_error.h"
#include "core/client.h"
#include "protocol/app.h"
#include "shared/unique_fd.h"
#include "sys/connection.h"
#include "sys/console.h"

// The numbers are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

using solibre::display::Client;
using solibre::display::SendPacket;
using solibre::display::UniqueFd;
using solibre::display::testing::Expect;
using solibre::display::testing::WrittenToStandardError;
namespace app = solibre::display::protocol::app;

constexpr int kSwatchFd = 41;

struct Ends {
  UniqueFd client;
  UniqueFd worker;
};

Ends MakeEnds() {
  std::array<int, 2> fds{};
  Expect(::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, fds.data()) ==
         0);
  return {UniqueFd(fds[0]), UniqueFd(fds[1])};
}

// What the worker says: the message as a packet on its end.
template <typename Message>
void Say(const Ends &ends, const Message &message) {
  auto packet = Encode(message);
  Expect(packet.has_value());
  if (packet) {
    Expect(SendPacket(ends.worker.Get(), *packet));
  }
}

// The client's status for what the worker said, and what the client printed.
// The worker's end is closed when `worker_hangs_up`, after what it said.
struct Outcome {
  int status = -1;
  std::string printed;
};

Outcome Serving(Ends &ends, bool worker_hangs_up = true) {
  if (worker_hangs_up) {
    ends.worker.Reset();
  }
  Client client("Notes", kSwatchFd);
  Outcome outcome;
  outcome.printed = WrittenToStandardError([&] {
    outcome.status = solibre::display::Serve(ends.client.Get(), client);
    // The line is read back whatever the client printed.
    solibre::display::PrintLine("end");
  });
  return outcome;
}

void TestAConnectionThatEndsIsStatusZero() {
  Ends ends = MakeEnds();
  const Outcome outcome = Serving(ends);
  Expect(outcome.status == 0);
  Expect(outcome.printed == "end\n");
}

void TestAFirstMessageThatIsNoHelloIsStatusOneWithItsLine() {
  Ends ends = MakeEnds();
  Say(ends, app::Session{0});
  const Outcome outcome = Serving(ends);
  Expect(outcome.status == 1);
  Expect(outcome.printed == "test-client: expected hello\nend\n");
}

void TestAHelloWithNoCommonVersionIsStatusOneWithItsLine() {
  Ends ends = MakeEnds();
  Say(ends, app::Hello{2, 3});
  const Outcome outcome = Serving(ends);
  Expect(outcome.status == 1);
  Expect(outcome.printed == "test-client: no common version\nend\n");
}

void TestAPacketThatIsNoMessageIsStatusOneWithItsProblem() {
  Ends ends = MakeEnds();
  Say(ends, app::Hello{1, 1});
  const std::array<char, 1> junk{'\xff'};
  Expect(::send(ends.worker.Get(), junk.data(), junk.size(), 0) == 1);
  const Outcome outcome = Serving(ends);
  Expect(outcome.status == 1);
  Expect(outcome.printed.starts_with("test-client: "));
}

void TestACloseEndsTheClientWithStatusZeroAndReadsNoMore() {
  Ends ends = MakeEnds();
  Say(ends, app::Hello{1, 1});
  Say(ends, app::Session{0});
  Say(ends, app::Close{1});
  Say(ends, app::Close{1});
  const Outcome outcome = Serving(ends, false);
  Expect(outcome.status == 0);
  Expect(outcome.printed == "end\n");
  // The second `close` is still waiting to be read.
  char byte = 0;
  Expect(::recv(ends.client.Get(), &byte, 1, MSG_DONTWAIT | MSG_PEEK) == 1);
  // The worker heard the client's hello, join, window and its end.
  int packets = 0;
  while (::recv(ends.worker.Get(), &byte, 1, MSG_DONTWAIT | MSG_TRUNC) >= 0) {
    ++packets;
  }
  Expect(packets > 4);
}

void TestAWorkerThatHasGoneIsTheEndOfTheClientsWorkWithStatusZero() {
  Ends ends = MakeEnds();
  Say(ends, app::Hello{1, 1});
  Say(ends, app::Session{0});
  // The client's replies to the session find nobody to read them.
  const Outcome outcome = Serving(ends);
  Expect(outcome.status == 0);
  Expect(outcome.printed == "end\n");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

int main() {
  TestAConnectionThatEndsIsStatusZero();
  TestAFirstMessageThatIsNoHelloIsStatusOneWithItsLine();
  TestAHelloWithNoCommonVersionIsStatusOneWithItsLine();
  TestAPacketThatIsNoMessageIsStatusOneWithItsProblem();
  TestACloseEndsTheClientWithStatusZeroAndReadsNoMore();
  TestAWorkerThatHasGoneIsTheEndOfTheClientsWorkWithStatusZero();
  return check_status();
}
