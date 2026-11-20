// Covers: seat-helper-split R15, R16, R18, R19
//
// One try's link to a helper over a listening socket played by the test: a
// non-blocking connect that gives the helper's pidfd, a full listen queue that
// fails the try at once with `EAGAIN`, a failed try that leaves nothing open,
// a socket closed apart from the pidfd, the greeting with its 100 ms bound, a
// read with a bound, and the drain that reads behind a reset (Arrived).
#include "sys/helper_link.h"

#include <cerrno>
#include <chrono>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../support/check.h"
#include "../../expect.h"
#include "../../scratch_tree.h"
#include "listening_helper.h"
#include "protocol/devices.h"
#include "shared/transport.h"
#include "shared/unique_fd.h"
#include "sys/helper_read.h"

// The times are the spec's own: 100 ms for a `hello`.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace devices = solibre::display::protocol::devices;
using solibre::display::DevicesInterface;
using solibre::display::DrainFrom;
using solibre::display::Greet;
using solibre::display::HelloPacket;
using solibre::display::HelperLink;
using solibre::display::ListeningHelper;
using solibre::display::OpenDescriptorCount;
using solibre::display::ReadFrom;
using solibre::display::RunTreeCases;
using solibre::display::ScratchTree;
using solibre::display::StoppingPacket;
using solibre::display::UniqueFd;
using solibre::display::testing::Expect;

using std::chrono::milliseconds;
using Clock = std::chrono::steady_clock;

// What the helper side received, decoded as the helper decodes the core's.
std::optional<devices::FromCore> ReadAsHelper(const UniqueFd &connection) {
  auto received =
      solibre::display::Receive(connection.Get(), devices::kMaxSize);
  Expect(received.has_value());
  if (!received) {
    return std::nullopt;
  }
  std::optional<solibre::display::Incoming> packet = *std::move(received);
  Expect(packet.has_value());
  if (!packet) {
    return std::nullopt;
  }
  auto message = devices::DecodeFromCore(*std::move(packet));
  Expect(message.has_value());
  return message ? std::optional(*std::move(message)) : std::nullopt;
}

void ExpectTryFails(HelperLink &link, int error) {
  const auto tried = link.TryConnect();
  Expect(!tried.has_value());
  if (!tried) {
    Expect(tried.error() == error);
  }
  Expect(link.Fd() == -1);
  Expect(link.PidFd() == -1);
}

void TestATryConnectsAndGivesTheHelpersPidfd(const ScratchTree &tree) {
  const ListeningHelper helper(tree.Root(), "devices", 4);
  HelperLink link(helper.Path());
  Expect(link.TryConnect().has_value());
  Expect(link.Connected());
  Expect(link.Fd() >= 0);
  Expect(link.PidFd() >= 0);
  // The helper here is this process, which runs.
  Expect(!link.ProcessEnded());
  const UniqueFd connection = helper.Accept();
  Expect(connection.Valid());
}

void TestATryToAMissingSocketFailsWithItsErrnoAndLeavesNothingOpen(
    const ScratchTree &tree) {
  const std::size_t before = OpenDescriptorCount();
  HelperLink link(tree.Root() + "/none");
  ExpectTryFails(link, ENOENT);
  Expect(OpenDescriptorCount() == before);
}

void TestAPathThatCannotBeAnAddressFailsWithEnametoolong(
    const ScratchTree &tree) {
  HelperLink link(tree.Root() + "/" + std::string(200, 'x'));
  ExpectTryFails(link, ENAMETOOLONG);
}

// A helper that does not accept: its queue fills, and a try then fails at
// once, where a blocking connect would wait until the helper accepts.
void TestAFullListenQueueFailsAtOnceWithEagain(const ScratchTree &tree) {
  const ListeningHelper helper(tree.Root(), "devices", 1);
  std::vector<HelperLink> queued;
  std::optional<int> failure;
  const auto start = Clock::now();
  for (int tries = 0; tries < 6 && !failure; ++tries) {
    HelperLink link(helper.Path());
    const auto tried = link.TryConnect();
    if (tried) {
      queued.push_back(std::move(link));
    } else {
      failure = tried.error();
    }
  }
  Expect(failure == std::optional<int>(EAGAIN));
  Expect(Clock::now() - start < milliseconds(500));
}

void TestCloseSocketKeepsThePidfdAndClosePidFdClosesIt(
    const ScratchTree &tree) {
  const ListeningHelper helper(tree.Root(), "devices", 4);
  HelperLink link(helper.Path());
  Expect(link.TryConnect().has_value());
  link.CloseSocket();
  Expect(!link.Connected());
  Expect(link.Fd() == -1);
  Expect(link.PidFd() >= 0);
  Expect(!link.ProcessEnded());
  link.ClosePidFd();
  Expect(link.PidFd() == -1);
}

void TestCloseClosesTheSocketAndThePidfd(const ScratchTree &tree) {
  const std::size_t before = OpenDescriptorCount();
  const ListeningHelper helper(tree.Root(), "devices", 4);
  const std::size_t listening = OpenDescriptorCount();
  HelperLink link(helper.Path());
  Expect(link.TryConnect().has_value());
  Expect(OpenDescriptorCount() == listening + 2);
  link.Close();
  Expect(OpenDescriptorCount() == listening);
  Expect(listening > before);
}

// ---- The greeting and the reads ----

// Connects a link to `helper`, and the connection the helper accepted.
struct Connected {
  HelperLink link;
  UniqueFd helper_side;
};

Connected Connect(const ListeningHelper &helper) {
  Connected connected{HelperLink(helper.Path()), UniqueFd()};
  Expect(connected.link.TryConnect().has_value());
  connected.helper_side = helper.Accept();
  return connected;
}

void TestGreetAnswersTheHelpersHelloWithTheCoresOwn(const ScratchTree &tree) {
  const ListeningHelper helper(tree.Root(), "devices", 4);
  const Connected connected = Connect(helper);
  Expect(solibre::display::Send(connected.helper_side.Get(), HelloPacket(1, 1))
             .has_value());
  Expect(
      Greet<DevicesInterface>(connected.link, milliseconds(100)).has_value());
  const auto answer = ReadAsHelper(connected.helper_side);
  const auto *hello = answer ? std::get_if<devices::Hello>(&*answer) : nullptr;
  Expect(hello != nullptr);
  if (hello != nullptr) {
    Expect(hello->min_version == devices::kMinVersion);
    Expect(hello->max_version == devices::kMaxVersion);
  }
}

void TestAHelloNotInBy100MillisecondsGivesEtimedout(const ScratchTree &tree) {
  const ListeningHelper helper(tree.Root(), "devices", 4);
  const Connected connected = Connect(helper);
  const auto start = Clock::now();
  const auto greeted =
      Greet<DevicesInterface>(connected.link, milliseconds(100));
  const auto waited = Clock::now() - start;
  Expect(!greeted.has_value());
  if (!greeted) {
    Expect(greeted.error() == ETIMEDOUT);
  }
  Expect(waited >= milliseconds(100));
  Expect(waited < milliseconds(900));
}

void TestAConnectionThatEndsBeforeTheHelloGivesEconnreset(
    const ScratchTree &tree) {
  const ListeningHelper helper(tree.Root(), "devices", 4);
  Connected connected = Connect(helper);
  connected.helper_side.Reset();
  const auto greeted =
      Greet<DevicesInterface>(connected.link, milliseconds(100));
  Expect(!greeted.has_value());
  if (!greeted) {
    Expect(greeted.error() == ECONNRESET);
  }
}

void TestAFirstMessageThatIsNotAHelloOrAgreesNoVersionGivesEproto(
    const ScratchTree &tree) {
  const ListeningHelper helper(tree.Root(), "devices", 4);
  solibre::display::Outgoing garbage;
  garbage.bytes = {static_cast<std::byte>(0xff)};
  for (const auto &first : {StoppingPacket(), HelloPacket(7, 8), garbage}) {
    const Connected connected = Connect(helper);
    Expect(
        solibre::display::Send(connected.helper_side.Get(), first).has_value());
    const auto greeted =
        Greet<DevicesInterface>(connected.link, milliseconds(100));
    Expect(!greeted.has_value());
    if (!greeted) {
      Expect(greeted.error() == EPROTO);
    }
  }
}

void TestReadFromWaitsItsBoundAndThenGivesEtimedout(const ScratchTree &tree) {
  const ListeningHelper helper(tree.Root(), "devices", 4);
  const Connected connected = Connect(helper);
  const auto start = Clock::now();
  const auto message =
      ReadFrom<DevicesInterface>(connected.link, milliseconds(50));
  const auto waited = Clock::now() - start;
  Expect(!message.has_value());
  if (!message) {
    Expect(message.error().error == ETIMEDOUT);
  }
  Expect(waited >= milliseconds(50));
  Expect(waited < milliseconds(900));
}

void TestReadFromGivesAMessageThatWaits(const ScratchTree &tree) {
  const ListeningHelper helper(tree.Root(), "devices", 4);
  const Connected connected = Connect(helper);
  Expect(solibre::display::Send(connected.helper_side.Get(), StoppingPacket())
             .has_value());
  const auto message =
      ReadFrom<DevicesInterface>(connected.link, milliseconds(50));
  Expect(message.has_value());
  Expect(message && std::holds_alternative<devices::Stopping>(*message));
}

void TestReadFromGivesEconnresetForAnEndAndEprotoForAPacketTheDecoderRejects(
    const ScratchTree &tree) {
  const ListeningHelper helper(tree.Root(), "devices", 4);
  const Connected rejected = Connect(helper);
  solibre::display::Outgoing garbage;
  garbage.bytes = {static_cast<std::byte>(0xff)};
  Expect(
      solibre::display::Send(rejected.helper_side.Get(), garbage).has_value());
  const auto bad = ReadFrom<DevicesInterface>(rejected.link, milliseconds(50));
  Expect(!bad.has_value());
  if (!bad) {
    Expect(bad.error().error == EPROTO);
    Expect(!bad.error().problem.empty());
  }
  Connected ended = Connect(helper);
  ended.helper_side.Reset();
  const auto gone = ReadFrom<DevicesInterface>(ended.link, milliseconds(50));
  Expect(!gone.has_value());
  if (!gone) {
    Expect(gone.error().error == ECONNRESET);
  }
}

// ---- The drain ----

void TestTheDrainReadsWhatWaitsAndStopsWithNoEnd(const ScratchTree &tree) {
  const ListeningHelper helper(tree.Root(), "devices", 4);
  const Connected connected = Connect(helper);
  Expect(solibre::display::Send(connected.helper_side.Get(), StoppingPacket())
             .has_value());
  int read = 0;
  const bool ended =
      DrainFrom<DevicesInterface>(connected.link, [&read](const auto &message) {
        Expect(message.has_value());
        ++read;
        return true;
      });
  Expect(read == 1);
  Expect(!ended);
}

void TestTheDrainTakesAHandlersStopAsNoEnd(const ScratchTree &tree) {
  const ListeningHelper helper(tree.Root(), "devices", 4);
  const Connected connected = Connect(helper);
  for (int sent = 0; sent < 2; ++sent) {
    Expect(solibre::display::Send(connected.helper_side.Get(), StoppingPacket())
               .has_value());
  }
  int read = 0;
  const bool ended = DrainFrom<DevicesInterface>(
      connected.link, [&read](const auto & /*message*/) {
        ++read;
        return false;
      });
  Expect(read == 1);
  Expect(!ended);
}

void TestAnEndOfFileIsTheEnd(const ScratchTree &tree) {
  const ListeningHelper helper(tree.Root(), "devices", 4);
  Connected connected = Connect(helper);
  Expect(solibre::display::Send(connected.helper_side.Get(), StoppingPacket())
             .has_value());
  connected.helper_side.Reset();
  int read = 0;
  const bool ended = DrainFrom<DevicesInterface>(
      connected.link, [&read](const auto & /*message*/) {
        ++read;
        return true;
      });
  Expect(read == 1);
  Expect(ended);
}

// A `SOCK_SEQPACKET` socket reports a reset before the packets still queued: a
// helper that sent two messages and closed with a request of the core's unread
// is read to its last message, behind the reset.
void TestTheDrainReadsBehindAReset(const ScratchTree &tree) {
  const ListeningHelper helper(tree.Root(), "devices", 4);
  Connected connected = Connect(helper);
  Expect(solibre::display::Send(connected.helper_side.Get(), HelloPacket(1, 1))
             .has_value());
  Expect(solibre::display::Send(connected.helper_side.Get(), StoppingPacket())
             .has_value());
  // A request of the core's, which the helper never reads.
  Expect(connected.link.Send(HelloPacket(1, 1)).has_value());
  connected.helper_side.Reset();
  // The first read is the reset itself.
  const auto reset = connected.link.ReceiveQueued(devices::kMaxSize);
  Expect(!reset.has_value());
  if (!reset) {
    Expect(reset.error() == ECONNRESET);
  }
  std::vector<bool> kinds;
  const bool ended = DrainFrom<DevicesInterface>(
      connected.link, [&kinds](const auto &message) {
        Expect(message.has_value());
        kinds.push_back(message &&
                        std::holds_alternative<devices::Stopping>(*message));
        return true;
      });
  Expect(ended);
  Expect(kinds == (std::vector<bool>{false, true}));
}

void TestTheDrainTakesTheResetAsTheEndAndReadsOn(const ScratchTree &tree) {
  const ListeningHelper helper(tree.Root(), "devices", 4);
  Connected connected = Connect(helper);
  Expect(solibre::display::Send(connected.helper_side.Get(), StoppingPacket())
             .has_value());
  Expect(connected.link.Send(HelloPacket(1, 1)).has_value());
  connected.helper_side.Reset();
  int read = 0;
  const bool ended =
      DrainFrom<DevicesInterface>(connected.link, [&read](const auto &message) {
        Expect(message && std::holds_alternative<devices::Stopping>(*message));
        ++read;
        return true;
      });
  Expect(ended);
  Expect(read == 1);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  RunTreeCases(
      argc, argv,
      {TestATryConnectsAndGivesTheHelpersPidfd,
       TestATryToAMissingSocketFailsWithItsErrnoAndLeavesNothingOpen,
       TestAPathThatCannotBeAnAddressFailsWithEnametoolong,
       TestAFullListenQueueFailsAtOnceWithEagain,
       TestCloseSocketKeepsThePidfdAndClosePidFdClosesIt,
       TestCloseClosesTheSocketAndThePidfd,
       TestGreetAnswersTheHelpersHelloWithTheCoresOwn,
       TestAHelloNotInBy100MillisecondsGivesEtimedout,
       TestAConnectionThatEndsBeforeTheHelloGivesEconnreset,
       TestAFirstMessageThatIsNotAHelloOrAgreesNoVersionGivesEproto,
       TestReadFromWaitsItsBoundAndThenGivesEtimedout,
       TestReadFromGivesAMessageThatWaits,
       TestReadFromGivesEconnresetForAnEndAndEprotoForAPacketTheDecoderRejects,
       TestTheDrainReadsWhatWaitsAndStopsWithNoEnd,
       TestTheDrainTakesAHandlersStopAsNoEnd, TestAnEndOfFileIsTheEnd,
       TestTheDrainReadsBehindAReset,
       TestTheDrainTakesTheResetAsTheEndAndReadsOn});
  return check_status();
}
