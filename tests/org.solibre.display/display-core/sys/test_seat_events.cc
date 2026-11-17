// Covers: scene-workers R5, R18, R20, R41, R45, display-core R3
//
// The seat client's asynchronous side against a helper played by the test over
// a socket pair: each request tagged with its purpose and each `reply` given
// back with it, in the order they were sent, `ended` between them, libinput's
// own `open` and `close` waiting for their own replies while keeping the
// others for the loop, and every answer nobody asked for a protocol error.
#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../support/check.h"
#include "../../expect.h"
#include "core/seat_queue.h"
#include "failed_with.h"
#include "open_path.h"
#include "protocol/seat.h"
#include "scripted_helper.h"
#include "shared/transport.h"
#include "shared/unique_fd.h"
#include "sys/seat_client.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
namespace {

using solibre::display::Answer;
using solibre::display::DescriptorFlags;
using solibre::display::FailedWith;
using solibre::display::MakeSocketPair;
using solibre::display::SeatAnswer;
using solibre::display::SeatClient;
using solibre::display::SeatEvent;
using solibre::display::SeatPurpose;
using solibre::display::SignalsWorker;
using solibre::display::StartsTestClient;
using solibre::display::StartsWorker;
using solibre::display::UniqueFd;
using solibre::display::testing::Expect;
namespace seat = solibre::display::protocol::seat;

constexpr int kReadOnly = O_RDONLY;

// A client over one end of a socket pair, and the test's end, which plays the
// helper: it takes what the client sent and sends what it likes.
struct Rig {
  Rig() : Rig(MakeSocketPair()) {}
  explicit Rig(std::pair<UniqueFd, UniqueFd> ends)
      : client(SeatClient::Adopt(std::move(ends.first))),
        helper(std::move(ends.second)) {}

  // The client's next request, as the helper decodes it.
  [[nodiscard]] std::optional<seat::FromCore> Request() const {
    auto received = solibre::display::Receive(helper.Get(), seat::kMaxSize);
    if (!received.has_value()) {
      return std::nullopt;
    }
    std::optional<solibre::display::Incoming> packet = *std::move(received);
    if (!packet.has_value()) {
      return std::nullopt;
    }
    auto message = seat::DecodeFromCore(std::move(*packet));
    if (!message.has_value()) {
      return std::nullopt;
    }
    return *std::move(message);
  }

  void Say(const Answer &answer) const {
    solibre::display::SendAnswer(helper.Get(), answer);
  }

  std::unique_ptr<SeatClient> client;
  UniqueFd helper;
};

Answer Ended(std::int32_t pid, seat::EndedHow how, std::int32_t value) {
  return solibre::display::Encoded(seat::Encode(seat::Ended{pid, how, value}));
}

UniqueFd SomeFile() {
  return UniqueFd(solibre::display::OpenPath("/dev/null", O_RDWR));
}

// The answer an event is, if it is one.
const SeatAnswer *AnswerIn(const std::vector<SeatEvent> &events,
                           std::size_t index) {
  return index < events.size() ? std::get_if<SeatAnswer>(&events.at(index))
                               : nullptr;
}

const seat::Ended *EndedIn(const std::vector<SeatEvent> &events,
                           std::size_t index) {
  return index < events.size() ? std::get_if<seat::Ended>(&events.at(index))
                               : nullptr;
}

void TestAStartWorkerRequestCarriesBothDescriptorsAndItsReplyComesBackWithItsPurpose() {
  Rig rig;
  const UniqueFd app = SomeFile();
  const UniqueFd channel = SomeFile();
  UniqueFd app_copy(::dup(app.Get()));
  UniqueFd channel_copy(::dup(channel.Get()));
  Expect(rig.client
             ->StartWorker(StartsWorker{3}, std::move(app_copy),
                           std::move(channel_copy))
             .has_value());
  const auto request = rig.Request();
  const auto *start =
      request.has_value() ? std::get_if<seat::StartWorker>(&*request) : nullptr;
  Expect(start != nullptr && start->app.Valid() && start->channel.Valid());
  rig.Say(solibre::display::Ok(321));
  Expect(!rig.client->OnReadable());
  const auto events = rig.client->TakeEvents();
  Expect(events.size() == 1);
  const auto *answer = AnswerIn(events, 0);
  Expect(answer != nullptr && answer->reply.value == 321 &&
         answer->reply.status == seat::ReplyStatus::kOk);
  Expect(answer != nullptr &&
         std::holds_alternative<StartsWorker>(answer->purpose));
  Expect(answer != nullptr &&
         std::get<StartsWorker>(answer->purpose).worker == 3);
}

void TestTheRequestsDescriptorsAreClosedOnceSent() {
  Rig rig;
  const int app = ::dup(STDIN_FILENO);
  const int channel = ::dup(STDIN_FILENO);
  Expect(
      rig.client->StartWorker(StartsWorker{3}, UniqueFd(app), UniqueFd(channel))
          .has_value());
  Expect(DescriptorFlags(app) == -1);
  Expect(DescriptorFlags(channel) == -1);
  Expect(rig.Request().has_value());
}

void TestSignalAndStartAppRepliesComeBackInTheOrderTheyWereSent() {
  Rig rig;
  Expect(
      rig.client->Signal(SignalsWorker{4}, seat::Signal{101, 9}).has_value());
  Expect(rig.client->StartApp(StartsTestClient{2}, "Solibre").has_value());
  const auto first = rig.Request();
  const auto second = rig.Request();
  const auto *signal =
      first.has_value() ? std::get_if<seat::Signal>(&*first) : nullptr;
  Expect(signal != nullptr && signal->pid == 101 && signal->signal == 9);
  const auto *app =
      second.has_value() ? std::get_if<seat::StartApp>(&*second) : nullptr;
  Expect(app != nullptr && app->title == "Solibre");
  rig.Say(solibre::display::Ok(0));
  rig.Say(solibre::display::Error(EAGAIN));
  Expect(!rig.client->OnReadable());
  const auto events = rig.client->TakeEvents();
  Expect(events.size() == 2);
  const auto *one = AnswerIn(events, 0);
  const auto *two = AnswerIn(events, 1);
  Expect(one != nullptr &&
         std::holds_alternative<SignalsWorker>(one->purpose) &&
         one->reply.status == seat::ReplyStatus::kOk);
  Expect(two != nullptr &&
         std::holds_alternative<StartsTestClient>(two->purpose) &&
         two->reply.status == seat::ReplyStatus::kError &&
         two->reply.value == EAGAIN);
}

void TestEndedComesBetweenRepliesAndKeepsItsPlace() {
  Rig rig;
  Expect(
      rig.client->Signal(SignalsWorker{4}, seat::Signal{101, 9}).has_value());
  rig.Say(Ended(100, seat::EndedHow::kKilled, 11));
  rig.Say(solibre::display::Ok(0));
  rig.Say(Ended(101, seat::EndedHow::kExited, 0));
  Expect(!rig.client->OnReadable());
  const auto events = rig.client->TakeEvents();
  Expect(events.size() == 3);
  const auto *first = EndedIn(events, 0);
  Expect(first != nullptr && first->pid == 100 &&
         first->how == seat::EndedHow::kKilled && first->value == 11);
  Expect(AnswerIn(events, 1) != nullptr);
  const auto *last = EndedIn(events, 2);
  Expect(last != nullptr && last->pid == 101);
}

void TestAnEndedWithNoRequestWaitingIsAnEvent() {
  Rig rig;
  rig.Say(Ended(100, seat::EndedHow::kExited, 0));
  Expect(!rig.client->OnReadable());
  Expect(!rig.client->Lost());
  Expect(EndedIn(rig.client->TakeEvents(), 0) != nullptr);
}

void TestTakingEventsEmptiesThem() {
  Rig rig;
  rig.Say(Ended(100, seat::EndedHow::kExited, 0));
  Expect(!rig.client->OnReadable());
  Expect(rig.client->TakeEvents().size() == 1);
  Expect(rig.client->TakeEvents().empty());
}

void TestOnReadableTakesEveryWaitingMessageButNoMoreThanThereAre() {
  Rig rig;
  for (std::int32_t pid = 1; pid <= 5; ++pid) {
    rig.Say(Ended(pid, seat::EndedHow::kExited, 0));
  }
  Expect(!rig.client->OnReadable());
  Expect(rig.client->TakeEvents().size() == 5);
  // Nothing more waits, so it does not wait for more.
  Expect(!rig.client->OnReadable());
  Expect(rig.client->TakeEvents().empty());
}

void TestAReplyNobodyAskedForIsAProtocolErrorThatLosesTheHelper() {
  Rig rig;
  rig.Say(solibre::display::Ok(0));
  Expect(rig.client->OnReadable());
  Expect(rig.client->Lost());
  Expect(rig.client->TakeEvents().empty());
}

void TestAnOpenedForARequestThatOpensNothingLosesTheHelper() {
  Rig rig;
  Expect(
      rig.client->Signal(SignalsWorker{4}, seat::Signal{101, 9}).has_value());
  rig.Say(solibre::display::Opened(7, ::dup(STDIN_FILENO)));
  Expect(rig.client->OnReadable());
  Expect(rig.client->Lost());
}

void TestAHelloAfterTheHandshakeLosesTheHelper() {
  Rig rig;
  solibre::display::SendHello(rig.helper.Get(), {1, 1});
  Expect(rig.client->OnReadable());
  Expect(rig.client->Lost());
}

void TestAHelperThatHungUpLosesTheClientAtTheNextRequest() {
  Rig rig;
  rig.helper.Reset();
  Expect(
      !rig.client->Signal(SignalsWorker{4}, seat::Signal{101, 9}).has_value());
  Expect(rig.client->Lost());
  Expect(FailedWith(rig.client->StartApp(StartsTestClient{0}, "x"), ENODEV));
}

void TestARequestTheProtocolCannotCarryIsRefusedAndSendsNothing() {
  Rig rig;
  Expect(FailedWith(rig.client->StartApp(StartsTestClient{0}, ""), EINVAL));
  Expect(FailedWith(
      rig.client->StartApp(StartsTestClient{0}, std::string(65, 'a')), EINVAL));
  Expect(!rig.client->Lost());
  // A request that is sent after is the first the helper sees.
  Expect(rig.client->StartApp(StartsTestClient{0}, "ok").has_value());
  const auto request = rig.Request();
  Expect(request.has_value() &&
         std::holds_alternative<seat::StartApp>(*request));
}

void TestAnOpenKeepsTheRepliesThatComeBeforeItsOwnForTheLoop() {
  Rig rig;
  Expect(
      rig.client->Signal(SignalsWorker{4}, seat::Signal{101, 9}).has_value());
  // The helper answers the signal, reports an end, and then the open.
  rig.Say(solibre::display::Ok(0));
  rig.Say(Ended(100, seat::EndedHow::kKilled, 9));
  rig.Say(solibre::display::Opened(7, ::dup(STDIN_FILENO)));
  auto device = rig.client->Open("/virtual/devices/a", kReadOnly);
  Expect(device.has_value() && device->handle == 7);
  const auto events = rig.client->TakeEvents();
  Expect(events.size() == 2);
  const auto *answer = AnswerIn(events, 0);
  Expect(answer != nullptr &&
         std::holds_alternative<SignalsWorker>(answer->purpose));
  Expect(EndedIn(events, 1) != nullptr);
}

void TestAnOpenRefusedByAnErrorReplyStillKeepsTheEarlierReplies() {
  Rig rig;
  Expect(
      rig.client->Signal(SignalsWorker{4}, seat::Signal{101, 9}).has_value());
  rig.Say(solibre::display::Ok(0));
  rig.Say(solibre::display::Error(EACCES));
  Expect(FailedWith(rig.client->Open("/virtual/devices/a", kReadOnly), EACCES));
  Expect(AnswerIn(rig.client->TakeEvents(), 0) != nullptr);
  Expect(!rig.client->Lost());
}

void TestARequestAfterAnOpenIsAnsweredToItsOwnPurpose() {
  Rig rig;
  rig.Say(solibre::display::Opened(7, ::dup(STDIN_FILENO)));
  Expect(rig.client->Open("/virtual/devices/a", kReadOnly).has_value());
  Expect(
      rig.client->Signal(SignalsWorker{9}, seat::Signal{101, 9}).has_value());
  rig.Say(solibre::display::Ok(0));
  Expect(!rig.client->OnReadable());
  const auto events = rig.client->TakeEvents();
  const auto *answer = AnswerIn(events, 0);
  Expect(answer != nullptr &&
         std::holds_alternative<SignalsWorker>(answer->purpose) &&
         std::get<SignalsWorker>(answer->purpose).worker == 9);
}

void TestAClosesReplyIsWaitedForWhileTheLoopsRepliesAreKept() {
  Rig rig;
  rig.Say(solibre::display::Opened(7, ::dup(STDIN_FILENO)));
  auto device = rig.client->Open("/virtual/devices/a", kReadOnly);
  Expect(device.has_value());
  if (!device.has_value()) {
    return;
  }
  Expect(
      rig.client->Signal(SignalsWorker{4}, seat::Signal{101, 9}).has_value());
  rig.Say(solibre::display::Ok(0));
  rig.Say(solibre::display::Ok(0));
  rig.client->Close(std::move(*device));
  Expect(!rig.client->Lost());
  Expect(AnswerIn(rig.client->TakeEvents(), 0) != nullptr);
}

void TestAnOpenedAnsweringTheLoopsRequestLosesTheHelperDuringAnOpen() {
  Rig rig;
  Expect(
      rig.client->Signal(SignalsWorker{4}, seat::Signal{101, 9}).has_value());
  rig.Say(solibre::display::Opened(7, ::dup(STDIN_FILENO)));
  Expect(FailedWith(rig.client->Open("/virtual/devices/a", kReadOnly), EPROTO));
  Expect(rig.client->Lost());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

int main() {
  TestAStartWorkerRequestCarriesBothDescriptorsAndItsReplyComesBackWithItsPurpose();
  TestTheRequestsDescriptorsAreClosedOnceSent();
  TestSignalAndStartAppRepliesComeBackInTheOrderTheyWereSent();
  TestEndedComesBetweenRepliesAndKeepsItsPlace();
  TestAnEndedWithNoRequestWaitingIsAnEvent();
  TestTakingEventsEmptiesThem();
  TestOnReadableTakesEveryWaitingMessageButNoMoreThanThereAre();
  TestAReplyNobodyAskedForIsAProtocolErrorThatLosesTheHelper();
  TestAnOpenedForARequestThatOpensNothingLosesTheHelper();
  TestAHelloAfterTheHandshakeLosesTheHelper();
  TestAHelperThatHungUpLosesTheClientAtTheNextRequest();
  TestARequestTheProtocolCannotCarryIsRefusedAndSendsNothing();
  TestAnOpenKeepsTheRepliesThatComeBeforeItsOwnForTheLoop();
  TestAnOpenRefusedByAnErrorReplyStillKeepsTheEarlierReplies();
  TestARequestAfterAnOpenIsAnsweredToItsOwnPurpose();
  TestAClosesReplyIsWaitedForWhileTheLoopsRepliesAreKept();
  TestAnOpenedAnsweringTheLoopsRequestLosesTheHelperDuringAnOpen();
  return check_status();
}
