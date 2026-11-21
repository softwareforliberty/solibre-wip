// Covers: seat-helper-split R15, R16, R19, R21, R27
//
// The core's process client against process helpers played by processes of
// their own: the start's empty claim and its reply, requests held until the
// claim after a reconnect and then sent in order, a helper that answers one
// request and ends with a second unread (only the second is sent again), a
// claim reply other than `ok`, a packet the decoder rejects, an `ended gone`
// with a value and a message after `stopping` as protocol errors, the claim's
// pids over the wire, an end or a stop before the start's claim reply tried
// again and, kept up to 10 seconds, given up with `ECONNRESET`, a reply not in
// by 10 seconds after `started_at` given up with `ETIMEDOUT`, and a failed
// send's change.
#include "sys/process_client.h"

#include <fcntl.h>

#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../support/check.h"
#include "../../expect.h"
#include "../../scratch_tree.h"
#include "core/process_queue.h"
#include "failed_with.h"
#include "forked_helper.h"
#include "listening_helper.h"
#include "open_path.h"
#include "protocol/processes.h"
#include "shared/transport.h"
#include "shared/unique_fd.h"
#include "sys/clock.h"
#include "sys/helper_connection.h"
#include "sys/helper_read.h"

// The values below are the spec's own: errnos, times and pids.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace processes = solibre::display::protocol::processes;
using solibre::display::AcceptCore;
using solibre::display::FailedWith;
using solibre::display::ForkedHelper;
using solibre::display::Greet;
using solibre::display::HelperBody;
using solibre::display::HelperChange;
using solibre::display::ListeningHelper;
using solibre::display::ProcessAnswer;
using solibre::display::ProcessClient;
using solibre::display::ProcessesInterface;
using solibre::display::ProcessEvent;
using solibre::display::Reached;
using solibre::display::RunOn;
using solibre::display::RunTreeCases;
using solibre::display::ScratchTree;
using solibre::display::StartsTestClient;
using solibre::display::StartsWorker;
using solibre::display::UniqueFd;
using solibre::display::testing::Expect;

using Change = HelperChange::Kind;
using Clock = std::chrono::steady_clock;

// ---- The helpers the cases play against ----

void Reply(const UniqueFd &connection, processes::ReplyStatus status,
           std::uint32_t value) {
  solibre::display::SendPacket(
      connection, processes::Encode(processes::Reply{status, value}));
}

// What the core sent, as the helper decodes it; nothing at the end.
std::optional<processes::FromCore> Next(const UniqueFd &connection) {
  return solibre::display::NextRequest(
      connection, [](solibre::display::Incoming &&incoming) {
        return processes::DecodeFromCore(std::move(incoming));
      });
}

// A reply carrying the number of descriptors the request came with.
void ServeOne(const UniqueFd &connection, const processes::FromCore &request,
              std::uint32_t served) {
  if (const auto *worker = std::get_if<processes::StartWorker>(&request)) {
    const std::uint32_t descriptors =
        static_cast<std::uint32_t>(worker->app.Valid()) +
        static_cast<std::uint32_t>(worker->channel.Valid());
    Reply(connection, processes::ReplyStatus::kOk, descriptors * 100 + served);
  } else {
    Reply(connection, processes::ReplyStatus::kOk, served);
  }
}

// Serves the requests of one connection after its claim: each answered `ok`
// with the number of requests served so far.
void ServeRequests(const UniqueFd &connection) {
  std::uint32_t served = 0;
  while (const auto request = Next(connection)) {
    ServeOne(connection, *request, ++served);
  }
}

// Reads the claim, which must be the first message, and answers it.
bool AnswerClaim(const UniqueFd &connection, processes::ReplyStatus status) {
  const auto claim = Next(connection);
  if (!claim || !std::holds_alternative<processes::Claim>(*claim)) {
    return false;
  }
  Reply(connection, status, 0);
  return true;
}

// Greets, answers the claim `ok`, serves requests, and runs on.
HelperBody Serves() {
  return [](const ListeningHelper &helper) {
    const UniqueFd connection = AcceptCore(helper);
    Greet<ProcessesInterface>(connection);
    if (AnswerClaim(connection, processes::ReplyStatus::kOk)) {
      ServeRequests(connection);
    }
    RunOn();
  };
}

// Greets, answers the claim `ok` and then says that a process ended.
HelperBody ServesAndReportsAnEnd() {
  return [](const ListeningHelper &helper) {
    const UniqueFd connection = AcceptCore(helper);
    Greet<ProcessesInterface>(connection);
    if (AnswerClaim(connection, processes::ReplyStatus::kOk)) {
      solibre::display::SendPacket(
          connection, processes::Encode(
                          processes::Ended{7, processes::EndedHow::kGone, 0}));
      ServeRequests(connection);
    }
    RunOn();
  };
}

// Greets, answers the claim `ok`, answers one request, waits for a second to
// arrive and ends with it unread.
HelperBody AnswersOneAndEndsWithASecondUnread() {
  return [](const ListeningHelper &helper) {
    const UniqueFd connection = AcceptCore(helper);
    Greet<ProcessesInterface>(connection);
    if (!AnswerClaim(connection, processes::ReplyStatus::kOk)) {
      return;
    }
    if (const auto first = Next(connection)) {
      ServeOne(connection, *first, 1);
    }
    solibre::display::WaitReadable(connection.Get());
  };
}

// Greets and answers the claim with an error.
HelperBody RefusesTheClaim() {
  return [](const ListeningHelper &helper) {
    const UniqueFd connection = AcceptCore(helper);
    Greet<ProcessesInterface>(connection);
    static_cast<void>(AnswerClaim(connection, processes::ReplyStatus::kError));
    RunOn();
  };
}

// Greets, reads the claim and answers with bytes no decoder accepts.
HelperBody AnswersTheClaimWithGarbage() {
  return [](const ListeningHelper &helper) {
    const UniqueFd connection = AcceptCore(helper);
    Greet<ProcessesInterface>(connection);
    static_cast<void>(Next(connection));
    solibre::display::Outgoing garbage;
    garbage.bytes = {static_cast<std::byte>(0xff)};
    solibre::display::SendOutgoing(connection, garbage);
    RunOn();
  };
}

// Greets, reads the claim and never answers it.
HelperBody NeverAnswersTheClaim() {
  return [](const ListeningHelper &helper) {
    const UniqueFd connection = AcceptCore(helper);
    Greet<ProcessesInterface>(connection);
    static_cast<void>(Next(connection));
    RunOn();
  };
}

// The first connection ends after its claim is read; the second is served.
HelperBody EndsTheFirstTryAfterItsClaim() {
  return [](const ListeningHelper &helper) {
    {
      const UniqueFd first = AcceptCore(helper);
      Greet<ProcessesInterface>(first);
      static_cast<void>(Next(first));
    }
    const UniqueFd second = AcceptCore(helper);
    Greet<ProcessesInterface>(second);
    if (AnswerClaim(second, processes::ReplyStatus::kOk)) {
      ServeRequests(second);
    }
    RunOn();
  };
}

// Greets, answers the claim `ok` and closes the connection.
HelperBody AnswersTheClaimAndCloses() {
  return [](const ListeningHelper &helper) {
    UniqueFd connection = AcceptCore(helper);
    Greet<ProcessesInterface>(connection);
    static_cast<void>(AnswerClaim(connection, processes::ReplyStatus::kOk));
    connection.Reset();
    RunOn();
  };
}

// Greets, answers the claim `ok` and then sends a reply nobody asked for.
HelperBody SendsAnUnaskedReply() {
  return [](const ListeningHelper &helper) {
    const UniqueFd connection = AcceptCore(helper);
    Greet<ProcessesInterface>(connection);
    if (AnswerClaim(connection, processes::ReplyStatus::kOk)) {
      Reply(connection, processes::ReplyStatus::kOk, 0);
    }
    RunOn();
  };
}

// Greets, answers the claim `ok` and then sends `ended gone` with a value,
// which the interface gives 0.
HelperBody SendsAGoneWithAValue() {
  return [](const ListeningHelper &helper) {
    const UniqueFd connection = AcceptCore(helper);
    Greet<ProcessesInterface>(connection);
    if (AnswerClaim(connection, processes::ReplyStatus::kOk)) {
      solibre::display::SendPacket(
          connection, processes::Encode(
                          processes::Ended{7, processes::EndedHow::kGone, 5}));
    }
    RunOn();
  };
}

// Greets, answers the claim `ok`, sends `stopping` and then a reply.
HelperBody SendsAReplyAfterStopping() {
  return [](const ListeningHelper &helper) {
    const UniqueFd connection = AcceptCore(helper);
    Greet<ProcessesInterface>(connection);
    if (AnswerClaim(connection, processes::ReplyStatus::kOk)) {
      solibre::display::SendPacket(connection,
                                   processes::Encode(processes::Stopping{}));
      Reply(connection, processes::ReplyStatus::kOk, 0);
    }
    RunOn();
  };
}

// The first connection is told to stop as the claim arrives: `stopping`, and
// the end. The second is served.
HelperBody StopsAtTheFirstClaim() {
  return [](const ListeningHelper &helper) {
    {
      const UniqueFd first = AcceptCore(helper);
      Greet<ProcessesInterface>(first);
      static_cast<void>(Next(first));
      solibre::display::SendPacket(first,
                                   processes::Encode(processes::Stopping{}));
    }
    const UniqueFd second = AcceptCore(helper);
    Greet<ProcessesInterface>(second);
    if (AnswerClaim(second, processes::ReplyStatus::kOk)) {
      ServeRequests(second);
    }
    RunOn();
  };
}

// Every connection ends after its claim is read, until the helper is killed.
HelperBody ClosesEveryConnectionAfterTheClaim() {
  return [](const ListeningHelper &helper) {
    while (true) {
      const UniqueFd connection = AcceptCore(helper);
      Greet<ProcessesInterface>(connection);
      static_cast<void>(Next(connection));
    }
  };
}

// Greets and reads the claim, which is answered `ok`, and then answers each
// request with the claim's size: its workers times 10 and its apps.
HelperBody ServesWithTheSizeOfTheClaim() {
  return [](const ListeningHelper &helper) {
    const UniqueFd connection = AcceptCore(helper);
    Greet<ProcessesInterface>(connection);
    const auto claim = Next(connection);
    const auto *held = claim ? std::get_if<processes::Claim>(&*claim) : nullptr;
    if (held == nullptr) {
      return;
    }
    Reply(connection, processes::ReplyStatus::kOk, 0);
    const auto size = static_cast<std::uint32_t>(held->workers.size() * 10 +
                                                 held->apps.size());
    while (const auto request = Next(connection)) {
      static_cast<void>(request);
      Reply(connection, processes::ReplyStatus::kOk, size);
    }
    RunOn();
  };
}

// ---- The cases ----

// A client connected and claimed at the start to the helper at `path`.
std::unique_ptr<ProcessClient> Started(const std::string &path) {
  auto client = ProcessClient::Create(path);
  Expect(client.has_value());
  if (!client) {
    return nullptr;
  }
  Expect((*client)->StartAtStart(solibre::display::NowMs()).has_value());
  return *std::move(client);
}

bool IsOpen(int fd) { return solibre::display::DescriptorFlags(fd) != -1; }

// Reads what the helper said, as the loop does when the socket is readable;
// waits for the socket first.
std::vector<ProcessEvent> Events(ProcessClient &client) {
  Expect(solibre::display::PollReadable(client.Fd(), 2000));
  client.OnReadable();
  return client.TakeEvents();
}

// Reads what the helper says until `count` events have come, as the loop does,
// and gives them.
std::vector<ProcessEvent> Gather(ProcessClient &client, std::size_t count) {
  std::vector<ProcessEvent> events;
  for (int reads = 0; reads < 20 && events.size() < count; ++reads) {
    const std::vector<ProcessEvent> batch = Events(client);
    events.insert(events.end(), batch.begin(), batch.end());
  }
  return events;
}

// The reply value of the answer in `events` at `at`, or none.
std::optional<std::uint32_t> ValueAt(const std::vector<ProcessEvent> &events,
                                     std::size_t at) {
  if (at >= events.size()) {
    return std::nullopt;
  }
  const auto *answer = std::get_if<ProcessAnswer>(&events.at(at));
  return answer != nullptr ? std::optional(answer->reply.value) : std::nullopt;
}

std::optional<std::size_t> EntryOf(const std::vector<ProcessEvent> &events,
                                   std::size_t at) {
  if (at >= events.size()) {
    return std::nullopt;
  }
  const auto *answer = std::get_if<ProcessAnswer>(&events.at(at));
  const auto *started = answer != nullptr
                            ? std::get_if<StartsTestClient>(&answer->purpose)
                            : nullptr;
  return started != nullptr ? std::optional(started->entry) : std::nullopt;
}

void TestTheStartClaimsWithNothingAndASendAfterItIsAnsweredInTurn(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/processes";
  const ForkedHelper helper(path, 4, Serves());
  const auto client = Started(path);
  Expect(client->StartApp(StartsTestClient{1}, "One").has_value());
  Expect(client->StartApp(StartsTestClient{2}, "Two").has_value());
  const auto events = Gather(*client, 2);
  Expect(events.size() == 2);
  Expect(ValueAt(events, 0) == std::optional<std::uint32_t>(1));
  Expect(ValueAt(events, 1) == std::optional<std::uint32_t>(2));
  Expect(EntryOf(events, 0) == std::optional<std::size_t>(1));
  Expect(EntryOf(events, 1) == std::optional<std::size_t>(2));
  Expect(client->TakeChange().kind == Change::kNone);
}

void TestAWorkerRequestCarriesItsTwoDescriptorsAndTheyAreClosedWhenAnswered(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/processes";
  const ForkedHelper helper(path, 4, Serves());
  const auto client = Started(path);
  UniqueFd app(solibre::display::OpenPath("/dev/null", O_RDONLY));
  UniqueFd channel(solibre::display::OpenPath("/dev/null", O_RDONLY));
  const int app_fd = app.Get();
  const int channel_fd = channel.Get();
  client->StartWorker(StartsWorker{3}, std::move(app), std::move(channel));
  // Sent and not answered: the client still holds them.
  Expect(IsOpen(app_fd) && IsOpen(channel_fd));
  const auto events = Gather(*client, 1);
  // 2 descriptors, as the first request served.
  Expect(ValueAt(events, 0) == std::optional<std::uint32_t>(201));
  Expect(!IsOpen(app_fd) && !IsOpen(channel_fd));
}

void TestEndedIsAnEventAfterTheClaimsReply(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/processes";
  const ForkedHelper helper(path, 4, ServesAndReportsAnEnd());
  const auto client = Started(path);
  const auto events = Gather(*client, 1);
  Expect(events.size() == 1);
  const auto *ended =
      events.empty() ? nullptr : std::get_if<processes::Ended>(&events.at(0));
  Expect(ended != nullptr);
  if (ended != nullptr) {
    Expect(ended->pid == 7);
    Expect(ended->how == processes::EndedHow::kGone);
  }
}

void TestATitleTheEncoderCannotCarryGivesEinvalAndIsNotQueued(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/processes";
  const ForkedHelper helper(path, 4, Serves());
  const auto client = Started(path);
  Expect(FailedWith(client->StartApp(StartsTestClient{1}, ""), EINVAL));
  Expect(FailedWith(client->StartApp(StartsTestClient{1}, std::string(65, 'x')),
                    EINVAL));
  // Nothing was sent: the first request the helper serves is this one.
  Expect(client->StartApp(StartsTestClient{2}, "Two").has_value());
  const auto events = Gather(*client, 1);
  Expect(ValueAt(events, 0) == std::optional<std::uint32_t>(1));
  Expect(EntryOf(events, 0) == std::optional<std::size_t>(2));
}

// ---- After a crash ----

// Connects the client to a first helper at `path`, kills it, and takes the
// client through the crash to the point where it is ready to try the next.
void CrashAndAwaitTheNextTry(ProcessClient &client,
                             const ForkedHelper &helper) {
  client.Survive();
  helper.Kill();
  Expect(solibre::display::PollReadable(client.Fd(), 2000));
  client.OnReadable();
  Expect(client.TakeChange().kind == Change::kEnded);
  client.SocketUnwatched();
  Expect(client.OnPidFd().kind == Reached::Kind::kCrashed);
  client.PidFdUnwatched();
}

void TestARequestsAfterAReconnectWaitForTheClaimsReplyAndThenGoInOrder(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/processes";
  auto first = std::make_unique<ForkedHelper>(path, 4, Serves());
  const auto client = Started(path);
  CrashAndAwaitTheNextTry(*client, *first);
  // While no helper is connected the requests are held, and so they are
  // after the connection, until the claim is answered.
  Expect(client->StartApp(StartsTestClient{1}, "One").has_value());
  const ForkedHelper second(path, 4, Serves());
  Expect(client->OnTimer().kind == Reached::Kind::kConnected);
  Expect(client->StartApp(StartsTestClient{2}, "Two").has_value());
  client->Claim(processes::Claim{});
  // The claim has been sent; the requests wait for its reply, which the first
  // read takes, and then go to the helper in order.
  const auto events = Gather(*client, 2);
  Expect(events.size() == 2);
  Expect(EntryOf(events, 0) == std::optional<std::size_t>(1));
  Expect(EntryOf(events, 1) == std::optional<std::size_t>(2));
  Expect(ValueAt(events, 0) == std::optional<std::uint32_t>(1));
  Expect(ValueAt(events, 1) == std::optional<std::uint32_t>(2));
  Expect(client->TakeChange().kind == Change::kNone);
}

void TestAHelperThatAnswersOneAndEndsWithASecondUnreadGetsOnlyTheSecondAgain(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/processes";
  const ForkedHelper first(path, 4, AnswersOneAndEndsWithASecondUnread());
  const auto client = Started(path);
  client->Survive();
  Expect(client->StartApp(StartsTestClient{1}, "One").has_value());
  Expect(client->StartApp(StartsTestClient{2}, "Two").has_value());
  first.WaitUntilEnded();
  // The answer of the first, then the end, which a reset comes before.
  const auto answered = Events(*client);
  Expect(answered.size() == 1);
  Expect(EntryOf(answered, 0) == std::optional<std::size_t>(1));
  Expect(client->TakeChange().kind == Change::kEnded);
  client->SocketUnwatched();
  Expect(client->OnPidFd().kind == Reached::Kind::kCrashed);
  client->PidFdUnwatched();
  const ForkedHelper second(path, 4, Serves());
  Expect(client->OnTimer().kind == Reached::Kind::kConnected);
  client->Claim(processes::Claim{});
  const auto events = Gather(*client, 1);
  // The second helper served one request: the second of the two, once.
  Expect(events.size() == 1);
  Expect(EntryOf(events, 0) == std::optional<std::size_t>(2));
  Expect(ValueAt(events, 0) == std::optional<std::uint32_t>(1));
}

// Takes the client through a crash of `first` to a connection to a new helper
// that does `next`, sends the claim, and reads what the helper says of it. The
// new helper, which runs until the caller lets it go.
std::unique_ptr<ForkedHelper> ReconnectTo(ProcessClient &client,
                                          const ForkedHelper &first,
                                          const std::string &path,
                                          const HelperBody &next) {
  CrashAndAwaitTheNextTry(client, first);
  auto second = std::make_unique<ForkedHelper>(path, 4, next);
  Expect(client.OnTimer().kind == Reached::Kind::kConnected);
  client.Claim(processes::Claim{});
  Expect(solibre::display::PollReadable(client.Fd(), 2000));
  client.OnReadable();
  return second;
}

void TestAClaimReplyOtherThanOkIsAProtocolError(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/processes";
  const ForkedHelper first(path, 4, Serves());
  const auto client = Started(path);
  const auto second = ReconnectTo(*client, first, path, RefusesTheClaim());
  const HelperChange change = client->TakeChange();
  Expect(change.kind == Change::kProtocolError);
  Expect(!change.problem.empty());
}

void TestAPacketTheDecoderRejectsIsAProtocolError(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/processes";
  const ForkedHelper first(path, 4, Serves());
  const auto client = Started(path);
  const auto second =
      ReconnectTo(*client, first, path, AnswersTheClaimWithGarbage());
  const HelperChange change = client->TakeChange();
  Expect(change.kind == Change::kProtocolError);
  Expect(!change.problem.empty());
}

void TestAReplyNobodyAskedForIsAProtocolError(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/processes";
  const ForkedHelper helper(path, 4, SendsAnUnaskedReply());
  const auto client = Started(path);
  Expect(solibre::display::PollReadable(client->Fd(), 2000));
  client->OnReadable();
  const HelperChange change = client->TakeChange();
  Expect(change.kind == Change::kProtocolError);
  Expect(!change.problem.empty());
}

void TestAnEndedGoneWithAValueIsAProtocolError(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/processes";
  const ForkedHelper helper(path, 4, SendsAGoneWithAValue());
  const auto client = Started(path);
  Expect(solibre::display::PollReadable(client->Fd(), 2000));
  client->OnReadable();
  const HelperChange change = client->TakeChange();
  Expect(change.kind == Change::kProtocolError);
  Expect(!change.problem.empty());
  Expect(client->TakeEvents().empty());
}

// R16: `stopping` is the last message a helper sends.
void TestAMessageAfterStoppingIsAProtocolError(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/processes";
  const ForkedHelper helper(path, 4, SendsAReplyAfterStopping());
  const auto client = Started(path);
  // The two messages may come in two reads.
  HelperChange change;
  for (int reads = 0; reads < 20 && change.kind == Change::kNone; ++reads) {
    Expect(solibre::display::PollReadable(client->Fd(), 2000));
    client->OnReadable();
    change = client->TakeChange();
  }
  Expect(change.kind == Change::kProtocolError);
  Expect(change.problem == "a message after stopping");
}

// R19: the pids the core holds go over the wire in the claim.
void TestTheClaimCarriesTheCoresWorkersAndApps(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/processes";
  const ForkedHelper first(path, 4, Serves());
  const auto client = Started(path);
  CrashAndAwaitTheNextTry(*client, first);
  const ForkedHelper second(path, 4, ServesWithTheSizeOfTheClaim());
  Expect(client->OnTimer().kind == Reached::Kind::kConnected);
  processes::Claim claim;
  claim.workers = {processes::Process{40}, processes::Process{41}};
  claim.apps = {processes::Process{42}};
  client->Claim(claim);
  Expect(client->StartApp(StartsTestClient{1}, "One").has_value());
  const auto events = Gather(*client, 1);
  // Two workers and an app: 2 * 10 + 1.
  Expect(ValueAt(events, 0) == std::optional<std::uint32_t>(21));
}

// ---- The start ----

void TestAClaimReplyOtherThanOkAtTheStartIsEprotoAtOnce(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/processes";
  const ForkedHelper helper(path, 4, RefusesTheClaim());
  auto client = ProcessClient::Create(path);
  Expect(client.has_value());
  const auto start = Clock::now();
  Expect(
      FailedWith((*client)->StartAtStart(solibre::display::NowMs()), EPROTO));
  Expect(Clock::now() - start < std::chrono::milliseconds(900));
  const HelperChange change = (*client)->TakeChange();
  Expect(change.kind == Change::kProtocolError);
  Expect(!change.problem.empty());
}

void TestADecoderRejectionAtTheStartIsEprotoAtOnce(const ScratchTree &tree) {
  const std::string path = tree.Root() + "/processes";
  const ForkedHelper helper(path, 4, AnswersTheClaimWithGarbage());
  auto client = ProcessClient::Create(path);
  Expect(client.has_value());
  Expect(
      FailedWith((*client)->StartAtStart(solibre::display::NowMs()), EPROTO));
  Expect((*client)->TakeChange().kind == Change::kProtocolError);
}

void TestAnEndBeforeTheStartsClaimReplyIsATryNotMadeAndIsTriedAgain(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/processes";
  const ForkedHelper helper(path, 4, EndsTheFirstTryAfterItsClaim());
  auto client = ProcessClient::Create(path);
  Expect(client.has_value());
  Expect((*client)->StartAtStart(solibre::display::NowMs()).has_value());
  // The second try is the connection that is served.
  Expect((*client)->StartApp(StartsTestClient{1}, "One").has_value());
  const auto events = Gather(**client, 1);
  Expect(ValueAt(events, 0) == std::optional<std::uint32_t>(1));
}

void TestAStopAtTheStartsClaimIsATryNotMadeAndIsTriedAgain(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/processes";
  const ForkedHelper helper(path, 4, StopsAtTheFirstClaim());
  auto client = ProcessClient::Create(path);
  Expect(client.has_value());
  // Not a protocol error: the second try is the connection that is served.
  Expect((*client)->StartAtStart(solibre::display::NowMs()).has_value());
  Expect((*client)->TakeChange().kind == Change::kNone);
  Expect((*client)->StartApp(StartsTestClient{1}, "One").has_value());
  const auto events = Gather(**client, 1);
  Expect(ValueAt(events, 0) == std::optional<std::uint32_t>(1));
}

// A fake clock that a test sets and whose sleeps pass its time at once.
class FakeClock final : public solibre::display::Clock {
 public:
  explicit FakeClock(double now) : now_(now) {}
  double NowMs() override { return now_; }
  void SleepMs(double milliseconds) override { now_ += milliseconds; }

 private:
  double now_;
};

void TestAClaimReplyNotInBy10SecondsAfterTheStartGivesEtimedout(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/processes";
  const ForkedHelper helper(path, 8, NeverAnswersTheClaim());
  // 9.9 seconds of the 10 have passed: the wait for the reply has 100 ms.
  FakeClock clock(9900);
  auto client = ProcessClient::Create(path, &clock);
  Expect(client.has_value());
  const auto start = Clock::now();
  Expect(FailedWith((*client)->StartAtStart(0), ETIMEDOUT));
  Expect(Clock::now() - start < std::chrono::milliseconds(2000));
}

void TestTriesThatKeepEndingBeforeTheReplyGiveUpWithEconnreset(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/processes";
  const ForkedHelper helper(path, 8, ClosesEveryConnectionAfterTheClaim());
  // 9.95 seconds of the 10 have passed: the first end before the reply is the
  // last try, whose error is given.
  FakeClock clock(9950);
  auto client = ProcessClient::Create(path, &clock);
  Expect(client.has_value());
  Expect(FailedWith((*client)->StartAtStart(0), ECONNRESET));
}

void TestAFailedSendGivesItsChangeAndLeavesTheLinkClosed(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/processes";
  const ForkedHelper helper(path, 4, AnswersTheClaimAndCloses());
  const auto client = Started(path);
  client->Survive();
  Expect(solibre::display::PollReadable(client->Fd(), 2000));
  // The helper has closed: this request cannot be sent.
  Expect(client->StartApp(StartsTestClient{1}, "One").has_value());
  Expect(client->TakeChange().kind == Change::kEnded);
  // The link is closed: the next request is held, and sends nothing.
  Expect(client->StartApp(StartsTestClient{2}, "Two").has_value());
  Expect(client->TakeChange().kind == Change::kNone);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  RunTreeCases(
      argc, argv,
      {TestTheStartClaimsWithNothingAndASendAfterItIsAnsweredInTurn,
       TestAWorkerRequestCarriesItsTwoDescriptorsAndTheyAreClosedWhenAnswered,
       TestEndedIsAnEventAfterTheClaimsReply,
       TestATitleTheEncoderCannotCarryGivesEinvalAndIsNotQueued,
       TestARequestsAfterAReconnectWaitForTheClaimsReplyAndThenGoInOrder,
       TestAHelperThatAnswersOneAndEndsWithASecondUnreadGetsOnlyTheSecondAgain,
       TestAClaimReplyOtherThanOkIsAProtocolError,
       TestAPacketTheDecoderRejectsIsAProtocolError,
       TestAReplyNobodyAskedForIsAProtocolError,
       TestAClaimReplyOtherThanOkAtTheStartIsEprotoAtOnce,
       TestADecoderRejectionAtTheStartIsEprotoAtOnce,
       TestAnEndBeforeTheStartsClaimReplyIsATryNotMadeAndIsTriedAgain,
       TestAClaimReplyNotInBy10SecondsAfterTheStartGivesEtimedout,
       TestAnEndedGoneWithAValueIsAProtocolError,
       TestAMessageAfterStoppingIsAProtocolError,
       TestTheClaimCarriesTheCoresWorkersAndApps,
       TestAStopAtTheStartsClaimIsATryNotMadeAndIsTriedAgain,
       TestTriesThatKeepEndingBeforeTheReplyGiveUpWithEconnreset,
       TestAFailedSendGivesItsChangeAndLeavesTheLinkClosed});
  return check_status();
}
