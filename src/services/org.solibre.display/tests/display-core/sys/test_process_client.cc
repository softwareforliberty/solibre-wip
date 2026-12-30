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
#include <unistd.h>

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

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../../../../../tests/support/cxx/failed_with.h"
#include "../../../../../../tests/support/cxx/open_path.h"
#include "../../../../../../tests/support/cxx/scratch_tree.h"
#include "core/process_queue.h"
#include "forked_helper.h"
#include "helper_scenes.h"
#include "kit/clock.h"
#include "kit/unique_fd.h"
#include "listening_helper.h"
#include "protocol/processes.h"
#include "shared/transport.h"
#include "sys/helper_connection.h"
#include "sys/helper_read.h"

// The values below are the spec's own: errnos, times and pids.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace processes = solibre::display::protocol::processes;
using solibre::display::ForkedHelper;
using solibre::display::GreetsThen;
using solibre::display::GreetsThenRunsOn;
using solibre::display::HelperChange;
using solibre::display::ProcessAnswer;
using solibre::display::ProcessClient;
using solibre::display::ProcessesInterface;
using solibre::display::ProcessEvent;
using solibre::display::Reached;
using solibre::display::StartsApp;
using solibre::display::StartsBundle;
using solibre::display::StartsDesktop;
using solibre::display::StartsWorker;
using solibre::kit::UniqueFd;
using solibre::testing::Expect;
using solibre::testing::FailedWith;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;

using Change = HelperChange::Kind;
using Clock = std::chrono::steady_clock;

// ---- The helpers the cases play against ----

void Reply(const UniqueFd &connection, processes::ReplyStatus status,
           std::uint32_t value) {
  solibre::display::SendPacket(
      connection,
      processes::Encode(processes::Reply{.status = status, .value = value}));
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
  } else if (const auto *bundle =
                 std::get_if<processes::StartBundle>(&request)) {
    // The request's strings are told by their lengths, and its descriptor.
    Reply(connection, processes::ReplyStatus::kOk,
          static_cast<std::uint32_t>(bundle->app.Valid()) * 1000 +
              static_cast<std::uint32_t>(bundle->folder.size()) * 10 + served);
  } else if (const auto *desktop =
                 std::get_if<processes::StartDesktop>(&request)) {
    Reply(connection, processes::ReplyStatus::kOk,
          static_cast<std::uint32_t>(desktop->app.Valid()) * 5000 + served);
  } else {
    Reply(connection, processes::ReplyStatus::kOk, served);
  }
}

// Serves the requests of one connection after its claim: each answered `ok`
// with the number of requests served so far.
void AnswerRequests(const UniqueFd &connection) {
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

// Greets, answers the claim `ok`, does `then` with the connection, and runs
// on.
template <typename Then>
solibre::display::HelperBody AfterTheClaim(Then then) {
  return GreetsThenRunsOn<ProcessesInterface>([then](UniqueFd &connection) {
    if (AnswerClaim(connection, processes::ReplyStatus::kOk)) {
      then(connection);
    }
  });
}

// Greets, answers the claim `ok`, serves requests, and runs on.
solibre::display::HelperBody Serves() { return AfterTheClaim(AnswerRequests); }

// Sends a packet that `Encode` made of `message`.
template <typename Message>
void Say(const UniqueFd &connection, const Message &message) {
  solibre::display::SendPacket(connection, processes::Encode(message));
}

// Greets, answers the claim `ok` and then says that a process ended.
solibre::display::HelperBody ServesAndReportsAnEnd() {
  return AfterTheClaim([](const UniqueFd &connection) {
    Say(connection,
        processes::Ended{
            .pid = 7, .how = processes::EndedHow::kGone, .value = 0});
    AnswerRequests(connection);
  });
}

// Greets, answers the claim `ok`, answers one request, waits for a second to
// arrive and ends with it unread.
solibre::display::HelperBody AnswersOneAndEndsWithASecondUnread() {
  return GreetsThen<ProcessesInterface>([](const UniqueFd &connection) {
    if (!AnswerClaim(connection, processes::ReplyStatus::kOk)) {
      return;
    }
    if (const auto first = Next(connection)) {
      ServeOne(connection, *first, 1);
    }
    solibre::display::WaitReadable(connection.Get());
  });
}

// Greets and answers the claim with an error.
solibre::display::HelperBody RefusesTheClaim() {
  return GreetsThenRunsOn<ProcessesInterface>([](const UniqueFd &connection) {
    static_cast<void>(AnswerClaim(connection, processes::ReplyStatus::kError));
  });
}

// Greets, reads the claim and answers with bytes no decoder accepts.
solibre::display::HelperBody AnswersTheClaimWithGarbage() {
  return GreetsThenRunsOn<ProcessesInterface>([](const UniqueFd &connection) {
    static_cast<void>(Next(connection));
    solibre::display::SendOutgoing(connection, solibre::display::Garbage());
  });
}

// Greets, reads the claim and never answers it.
solibre::display::HelperBody NeverAnswersTheClaim() {
  return GreetsThenRunsOn<ProcessesInterface>(
      [](const UniqueFd &connection) { static_cast<void>(Next(connection)); });
}

// The first connection ends after `first` is done with it; the second is
// served.
template <typename First>
solibre::display::HelperBody EndsTheFirstTryAfter(First first) {
  return [first](const auto &helper) {
    GreetsThen<ProcessesInterface>(first)(helper);
    AfterTheClaim(AnswerRequests)(helper);
  };
}

// The first connection ends after its claim is read; the second is served.
solibre::display::HelperBody EndsTheFirstTryAfterItsClaim() {
  return EndsTheFirstTryAfter(
      [](const UniqueFd &first) { static_cast<void>(Next(first)); });
}

// Greets, answers the claim `ok` and closes the connection.
solibre::display::HelperBody AnswersTheClaimAndCloses() {
  return GreetsThenRunsOn<ProcessesInterface>([](UniqueFd &connection) {
    static_cast<void>(AnswerClaim(connection, processes::ReplyStatus::kOk));
    connection.Reset();
  });
}

// Greets, answers the claim `ok` and then sends a reply nobody asked for.
solibre::display::HelperBody SendsAnUnaskedReply() {
  return AfterTheClaim([](const UniqueFd &connection) {
    Reply(connection, processes::ReplyStatus::kOk, 0);
  });
}

// Greets, answers the claim `ok` and then sends `ended gone` with a value,
// which the interface gives 0.
solibre::display::HelperBody SendsAGoneWithAValue() {
  return AfterTheClaim([](const UniqueFd &connection) {
    Say(connection,
        processes::Ended{
            .pid = 7, .how = processes::EndedHow::kGone, .value = 5});
  });
}

// Greets, answers the claim `ok`, sends `stopping` and then a reply.
solibre::display::HelperBody SendsAReplyAfterStopping() {
  return AfterTheClaim([](const UniqueFd &connection) {
    Say(connection, processes::Stopping{});
    Reply(connection, processes::ReplyStatus::kOk, 0);
  });
}

// The first connection is told to stop as the claim arrives: `stopping`, and
// the end. The second is served.
solibre::display::HelperBody StopsAtTheFirstClaim() {
  return EndsTheFirstTryAfter([](const UniqueFd &first) {
    static_cast<void>(Next(first));
    Say(first, processes::Stopping{});
  });
}

// Every connection ends after its claim is read, until the helper is killed.
solibre::display::HelperBody ClosesEveryConnectionAfterTheClaim() {
  return [](const auto &helper) {
    while (true) {
      GreetsThen<ProcessesInterface>([](const UniqueFd &connection) {
        static_cast<void>(Next(connection));
      })(helper);
    }
  };
}

// Greets and reads the claim, which is answered `ok`, and then answers each
// request with the claim's size: its workers times 10 and its apps.
solibre::display::HelperBody ServesWithTheSizeOfTheClaim() {
  return GreetsThenRunsOn<ProcessesInterface>([](const UniqueFd &connection) {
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
  });
}

// ---- The cases ----

// A client connected and claimed at the start to the helper at `path`.
std::unique_ptr<ProcessClient> Started(const std::string &path) {
  auto client = ProcessClient::Create(path);
  Expect(client.has_value());
  if (!client) {
    return nullptr;
  }
  Expect((*client)->StartAtStart(solibre::kit::NowMs()).has_value());
  return *std::move(client);
}

// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
// A helper that does `body` and a client started at it, in the test's tree.
struct Scene {
  Scene(const ScratchTree &tree, const solibre::display::HelperBody &body)
      : path(tree.Root() + "/processes"),
        helper(path, 4, body),
        client(Started(path)) {}

  std::string path;
  ForkedHelper helper;
  std::unique_ptr<ProcessClient> client;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

bool IsOpen(int fd) { return solibre::testing::DescriptorFlags(fd) != -1; }

// Reads what the helper said, as the loop does when the socket is readable;
// waits for the socket first.
std::vector<ProcessEvent> Events(ProcessClient &client) {
  Expect(solibre::display::PollReadable(client.Fd(), 2000));
  client.OnReadable();
  return client.TakeEvents();
}

// Two test clients, "One" and "Two", are asked for, as starts 1 and 2.
void StartTwoTestClients(ProcessClient &client) {
  Expect(client.StartTestClient(StartsApp{1}, "One").has_value());
  Expect(client.StartTestClient(StartsApp{2}, "Two").has_value());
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

// The answer in `events` at `at`, or none.
const ProcessAnswer *AnswerAt(const std::vector<ProcessEvent> &events,
                              std::size_t at) {
  return at < events.size() ? std::get_if<ProcessAnswer>(&events.at(at))
                            : nullptr;
}

// The reply value of the answer in `events` at `at`, or none.
std::optional<std::uint32_t> ValueAt(const std::vector<ProcessEvent> &events,
                                     std::size_t at) {
  const auto *answer = AnswerAt(events, at);
  return answer != nullptr ? std::optional(answer->reply.value) : std::nullopt;
}

// The entry of the test client that the answer at `at` was for, or none.
std::optional<std::size_t> EntryOf(const std::vector<ProcessEvent> &events,
                                   std::size_t at) {
  const auto *answer = AnswerAt(events, at);
  const auto *started =
      answer != nullptr ? std::get_if<StartsApp>(&answer->purpose) : nullptr;
  return started != nullptr ? std::optional(started->entry) : std::nullopt;
}

// Expects that the first request a helper serves is the one sent now.
void ExpectTheFirstRequestIsServed(ProcessClient &client) {
  Expect(client.StartTestClient(StartsApp{1}, "One").has_value());
  const auto events = Gather(client, 1);
  Expect(ValueAt(events, 0) == std::optional<std::uint32_t>(1));
}

void TestTheStartClaimsWithNothingAndASendAfterItIsAnsweredInTurn(
    const ScratchTree &tree) {
  const Scene scene(tree, Serves());
  const auto &client = scene.client;
  StartTwoTestClients(*client);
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
  const Scene scene(tree, Serves());
  const auto &client = scene.client;
  UniqueFd app(solibre::testing::OpenPath("/dev/null", O_RDONLY));
  UniqueFd channel(solibre::testing::OpenPath("/dev/null", O_RDONLY));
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
  const Scene scene(tree, ServesAndReportsAnEnd());
  const auto &client = scene.client;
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
  const Scene scene(tree, Serves());
  const auto &client = scene.client;
  Expect(FailedWith(client->StartTestClient(StartsApp{1}, std::string(65, 'x')),
                    EINVAL));
  // Nothing was sent: the first request the helper serves is this one.
  Expect(client->StartTestClient(StartsApp{2}, "Two").has_value());
  const auto events = Gather(*client, 1);
  Expect(ValueAt(events, 0) == std::optional<std::uint32_t>(1));
  Expect(EntryOf(events, 0) == std::optional<std::size_t>(2));
}

// Covers: desktop R7, R10
void TestABundleIsAskedForWithItsStringsAndItsDescriptorWhichIsClosed(
    const ScratchTree &tree) {
  const Scene scene(tree, Serves());
  const auto &client = scene.client;
  UniqueFd given(::dup(STDIN_FILENO));
  const int number = given.Get();
  Expect(client
             ->StartBundle(StartsBundle{3}, processes::BundleRoot::kMachine,
                           "one.app", "run", std::move(given))
             .has_value());
  const auto events = Gather(*client, 1);
  Expect(ValueAt(events, 0) == std::optional<std::uint32_t>(1000 + 70 + 1));
  const auto *answer =
      events.empty() ? nullptr : std::get_if<ProcessAnswer>(&events.at(0));
  Expect(answer != nullptr &&
         std::holds_alternative<StartsBundle>(answer->purpose));
  Expect(!IsOpen(number));
}

// Covers: desktop R10
void TestABundleWithAFolderOrEntryTheEncoderCannotCarryGivesEinvalAndIsNotQueued(
    const ScratchTree &tree) {
  const Scene scene(tree, Serves());
  const auto &client = scene.client;
  const auto start = [&client](const std::string &folder,
                               const std::string &entry) {
    return client->StartBundle(StartsBundle{1}, processes::BundleRoot::kEdition,
                               folder, entry, UniqueFd(::dup(STDIN_FILENO)));
  };
  Expect(FailedWith(start(std::string(256, 'x'), "run"), EINVAL));
  Expect(FailedWith(start("one.app", std::string(256, 'x')), EINVAL));
  Expect(FailedWith(start("", "run"), EINVAL));
  Expect(FailedWith(start("one.app", ""), EINVAL));
  // Nothing was sent: the first request the helper serves is this one.
  Expect(start("one.app", "run").has_value());
  const auto events = Gather(*client, 1);
  Expect(ValueAt(events, 0) == std::optional<std::uint32_t>(1000 + 70 + 1));
}

// Covers: desktop R11
void TestTheDesktopIsAskedForWithItsDescriptor(const ScratchTree &tree) {
  const Scene scene(tree, Serves());
  const auto &client = scene.client;
  client->StartDesktop(StartsDesktop{}, UniqueFd(::dup(STDIN_FILENO)));
  const auto events = Gather(*client, 1);
  Expect(ValueAt(events, 0) == std::optional<std::uint32_t>(5001));
  const auto *answer =
      events.empty() ? nullptr : std::get_if<ProcessAnswer>(&events.at(0));
  Expect(answer != nullptr &&
         std::holds_alternative<StartsDesktop>(answer->purpose));
}

// ---- After a crash ----

// Connects the client to a first helper at `path`, kills it, and takes the
// client through the crash to the point where it is ready to try the next.
void CrashAndAwaitTheNextTry(ProcessClient &client,
                             const ForkedHelper &helper) {
  client.Survive();
  helper.Kill();
  solibre::display::TakeTheCrash(client);
}

void TestARequestsAfterAReconnectWaitForTheClaimsReplyAndThenGoInOrder(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/processes";
  const auto first = std::make_unique<ForkedHelper>(path, 4, Serves());
  const auto client = Started(path);
  CrashAndAwaitTheNextTry(*client, *first);
  // While no helper is connected the requests are held, and so they are
  // after the connection, until the claim is answered.
  Expect(client->StartTestClient(StartsApp{1}, "One").has_value());
  const ForkedHelper second(path, 4, Serves());
  Expect(client->OnTimer().kind == Reached::Kind::kConnected);
  Expect(client->StartTestClient(StartsApp{2}, "Two").has_value());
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
  StartTwoTestClients(*client);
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
std::unique_ptr<ForkedHelper> ReconnectTo(
    ProcessClient &client, const ForkedHelper &first, const std::string &path,
    const solibre::display::HelperBody &next) {
  CrashAndAwaitTheNextTry(client, first);
  auto second = std::make_unique<ForkedHelper>(path, 4, next);
  Expect(client.OnTimer().kind == Reached::Kind::kConnected);
  client.Claim(processes::Claim{});
  Expect(solibre::display::PollReadable(client.Fd(), 2000));
  client.OnReadable();
  return second;
}

void TestAClaimReplyOtherThanOkIsAProtocolError(const ScratchTree &tree) {
  const Scene scene(tree, Serves());
  const auto second =
      ReconnectTo(*scene.client, scene.helper, scene.path, RefusesTheClaim());
  solibre::display::ExpectProtocolError(scene.client->TakeChange());
}

void TestAPacketTheDecoderRejectsIsAProtocolError(const ScratchTree &tree) {
  const Scene scene(tree, Serves());
  const auto second = ReconnectTo(*scene.client, scene.helper, scene.path,
                                  AnswersTheClaimWithGarbage());
  solibre::display::ExpectProtocolError(scene.client->TakeChange());
}

void TestAReplyNobodyAskedForIsAProtocolError(const ScratchTree &tree) {
  const Scene scene(tree, SendsAnUnaskedReply());
  const auto &client = scene.client;
  const HelperChange change = solibre::display::ReadsWhatWaits(*client);
  solibre::display::ExpectProtocolError(change);
}

void TestAnEndedGoneWithAValueIsAProtocolError(const ScratchTree &tree) {
  const Scene scene(tree, SendsAGoneWithAValue());
  const auto &client = scene.client;
  const HelperChange change = solibre::display::ReadsWhatWaits(*client);
  solibre::display::ExpectProtocolError(change);
  Expect(client->TakeEvents().empty());
}

// R16: `stopping` is the last message a helper sends.
void TestAMessageAfterStoppingIsAProtocolError(const ScratchTree &tree) {
  const Scene scene(tree, SendsAReplyAfterStopping());
  solibre::display::ExpectAMessageAfterStoppingIsAProtocolError(*scene.client);
}

// R19: the pids the core holds go over the wire in the claim.
void TestTheClaimCarriesTheCoresWorkersAndApps(const ScratchTree &tree) {
  const Scene scene(tree, Serves());
  const auto &client = scene.client;
  CrashAndAwaitTheNextTry(*client, scene.helper);
  const ForkedHelper second(scene.path, 4, ServesWithTheSizeOfTheClaim());
  Expect(client->OnTimer().kind == Reached::Kind::kConnected);
  processes::Claim claim;
  claim.workers = {processes::Process{40}, processes::Process{41}};
  claim.apps = {processes::Process{42}};
  client->Claim(claim);
  Expect(client->StartTestClient(StartsApp{1}, "One").has_value());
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
  Expect(FailedWith((*client)->StartAtStart(solibre::kit::NowMs()), EPROTO));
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
  Expect(FailedWith((*client)->StartAtStart(solibre::kit::NowMs()), EPROTO));
  Expect((*client)->TakeChange().kind == Change::kProtocolError);
}

void TestAnEndBeforeTheStartsClaimReplyIsATryNotMadeAndIsTriedAgain(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/processes";
  const ForkedHelper helper(path, 4, EndsTheFirstTryAfterItsClaim());
  auto client = ProcessClient::Create(path);
  Expect(client.has_value());
  Expect((*client)->StartAtStart(solibre::kit::NowMs()).has_value());
  // The second try is the connection that is served.
  ExpectTheFirstRequestIsServed(**client);
}

void TestAStopAtTheStartsClaimIsATryNotMadeAndIsTriedAgain(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/processes";
  const ForkedHelper helper(path, 4, StopsAtTheFirstClaim());
  auto client = ProcessClient::Create(path);
  Expect(client.has_value());
  // Not a protocol error: the second try is the connection that is served.
  Expect((*client)->StartAtStart(solibre::kit::NowMs()).has_value());
  Expect((*client)->TakeChange().kind == Change::kNone);
  ExpectTheFirstRequestIsServed(**client);
}

void TestAClaimReplyNotInBy10SecondsAfterTheStartGivesEtimedout(
    const ScratchTree &tree) {
  const std::string path = tree.Root() + "/processes";
  const ForkedHelper helper(path, 8, NeverAnswersTheClaim());
  // 9.9 seconds of the 10 have passed: the wait for the reply has 100 ms.
  solibre::display::FakeClock clock(9900);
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
  solibre::display::FakeClock clock(9950);
  auto client = ProcessClient::Create(path, &clock);
  Expect(client.has_value());
  Expect(FailedWith((*client)->StartAtStart(0), ECONNRESET));
}

void TestAFailedSendGivesItsChangeAndLeavesTheLinkClosed(
    const ScratchTree &tree) {
  const Scene scene(tree, AnswersTheClaimAndCloses());
  const auto &client = scene.client;
  client->Survive();
  Expect(solibre::display::PollReadable(client->Fd(), 2000));
  // The helper has closed: this request cannot be sent.
  Expect(client->StartTestClient(StartsApp{1}, "One").has_value());
  Expect(client->TakeChange().kind == Change::kEnded);
  // The link is closed: the next request is held, and sends nothing.
  Expect(client->StartTestClient(StartsApp{2}, "Two").has_value());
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
       TestABundleIsAskedForWithItsStringsAndItsDescriptorWhichIsClosed,
       TestABundleWithAFolderOrEntryTheEncoderCannotCarryGivesEinvalAndIsNotQueued,
       TestTheDesktopIsAskedForWithItsDescriptor,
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
