// Covers: pinned-folders R27, R28, R29, R31, R32, R33, R34
//
// The client library's session over scripted events and times: the list it
// shows with the requests not yet answered, the changes it reports, the
// reconnects, the one line and what Synced means.
#include "core/client_session.h"

#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "core/pin_list.h"
#include "core/pin_types.h"
#include "core/wire.h"

// The times are the spec's, in milliseconds.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::pinned_places::Answer;
using solibre::pinned_places::Changed;
using solibre::pinned_places::ClientSession;
using solibre::pinned_places::DecodeClient;
using solibre::pinned_places::DropRequest;
using solibre::pinned_places::EncodeHello;
using solibre::pinned_places::List;
using solibre::pinned_places::Loss;
using solibre::pinned_places::Packet;
using solibre::pinned_places::PinRequest;
using solibre::pinned_places::Refusal;
using solibre::pinned_places::Request;
using solibre::pinned_places::UnpinRequest;
using solibre::pinned_places::VersionRefused;
using solibre::pinned_places::Welcome;

constexpr const char *kLead = "lead: ";
constexpr const char *kLine =
    "lead: cannot reach the pinned-places service; keeping the pinned "
    "folders in memory\n";

// A session that has connected and been welcomed with `list`, with what it
// sent and reported so far taken.
ClientSession Welcomed(const List &list) {
  ClientSession session(kLead);
  session.Connected(0);
  CHECK(session.Received(Welcome{.version = 1, .list = list}, 0));
  static_cast<void>(session.TakeSends());
  static_cast<void>(session.TakeChange());
  return session;
}

// The requests among `sends`, in order.
std::vector<Request> RequestsIn(const std::vector<Packet> &sends) {
  std::vector<Request> requests;
  for (const Packet &packet : sends) {
    const auto event = DecodeClient(packet, false);
    if (event && std::holds_alternative<Request>(*event)) {
      requests.push_back(std::get<Request>(*event));
    }
  }
  return requests;
}

// Whether `requests` are the pins of `paths`, in order.
bool ArePins(const std::vector<Request> &requests,
             const std::vector<std::string> &paths) {
  if (requests.size() != paths.size()) {
    return false;
  }
  for (std::size_t i = 0; i < paths.size(); ++i) {
    const auto *pin = std::get_if<PinRequest>(&requests[i]);
    if (pin == nullptr || pin->path != paths[i]) {
      return false;
    }
  }
  return true;
}

// Whether `request` is a pin of `path`.
bool IsPin(const Request &request, const std::string &path) {
  const auto *pin = std::get_if<PinRequest>(&request);
  return pin != nullptr && pin->path == path;
}

void TestPinnedStartsEmptyAndShowsARequestAtOnce() {
  ClientSession session(kLead);
  CHECK(session.Pinned().empty());
  const auto changed = session.Request(PinRequest{"/a"}, 0);
  CHECK((changed == std::expected<bool, Refusal>(true)));
  CHECK((session.Pinned() == List{"/a"}));
}

void TestRequestsApplyInOrder() {
  ClientSession session(kLead);
  CHECK(session.Request(PinRequest{"/a"}, 0).has_value());
  CHECK(session.Request(PinRequest{"/b"}, 0).has_value());
  CHECK(session.Request(UnpinRequest{"/a"}, 0).has_value());
  CHECK((session.Pinned() == List{"/b"}));
}

void TestARequestThatChangesNothingSaysSo() {
  ClientSession session(kLead);
  CHECK(session.Request(PinRequest{"/a"}, 0).has_value());
  const auto again = session.Request(PinRequest{"/a"}, 0);
  CHECK((again == std::expected<bool, Refusal>(false)));
}

void TestARefusedRequestSendsAndChangesNothing() {
  ClientSession session = Welcomed({});
  const auto bad = session.Request(PinRequest{"not a path"}, 0);
  CHECK((bad == std::unexpected(Refusal::kInvalidPath)));
  CHECK(session.TakeSends().empty());
  CHECK(session.Pinned().empty());
  CHECK(!session.TakeChange().has_value());
}

void TestAFullListRefusesAnotherPin() {
  List full;
  for (int i = 0; i < 16; ++i) {
    full.push_back("/p" + std::to_string(i));
  }
  ClientSession session = Welcomed(full);
  const auto refused = session.Request(PinRequest{"/more"}, 0);
  CHECK((refused == std::unexpected(Refusal::kFull)));
  CHECK(session.TakeSends().empty());
}

void TestAWelcomedSessionSendsEachRequestAtOnce() {
  ClientSession session = Welcomed({});
  CHECK(session.Request(PinRequest{"/a"}, 0).has_value());
  CHECK(session.Request(DropRequest{"/a"}, 0).has_value());
  const std::vector<Request> sent = RequestsIn(session.TakeSends());
  CHECK(sent.size() == 2);
  if (sent.size() == 2) {
    CHECK(IsPin(sent[0], "/a"));
    CHECK(std::holds_alternative<DropRequest>(sent[1]));
  }
}

void TestConnectedSaysHelloFirst() {
  ClientSession session(kLead);
  session.Connected(0);
  CHECK((session.TakeSends() == std::vector<Packet>{EncodeHello()}));
}

void TestTheFirstListIsAChange() {
  ClientSession session(kLead);
  session.Connected(0);
  CHECK(session.Received(Welcome{.version = 1, .list = {"/a"}}, 0));
  CHECK((session.TakeChange() == std::optional<List>(List{"/a"})));
  CHECK(!session.TakeChange().has_value());
  CHECK((session.Pinned() == List{"/a"}));
}

void TestAFirstEmptyListIsNoChange() {
  ClientSession session(kLead);
  session.Connected(0);
  CHECK(session.Received(Welcome{.version = 1, .list = {}}, 0));
  CHECK(!session.TakeChange().has_value());
}

void TestAnotherClientsChangeIsReported() {
  ClientSession session = Welcomed({"/a"});
  CHECK(session.Received(Changed{.list = {"/a", "/b"}}, 0));
  CHECK((session.TakeChange() == std::optional<List>(List{"/a", "/b"})));
}

void TestTheSessionsOwnRequestIsNoChange() {
  ClientSession session = Welcomed({});
  CHECK(session.Request(PinRequest{"/a"}, 0).has_value());
  CHECK(!session.TakeChange().has_value());
}

void TestAnAnswerThatMatchesIsNoChange() {
  ClientSession session = Welcomed({});
  CHECK(session.Request(PinRequest{"/a"}, 0).has_value());
  CHECK(session.Received(Answer{.refused = std::nullopt, .list = {"/a"}}, 0));
  CHECK(!session.TakeChange().has_value());
}

void TestAnAnswerThatDiffersIsAChange() {
  ClientSession session = Welcomed({});
  CHECK(session.Request(PinRequest{"/a"}, 0).has_value());
  CHECK(session.Received(Answer{.refused = Refusal::kFull, .list = {"/z"}}, 0));
  CHECK((session.TakeChange() == std::optional<List>(List{"/z"})));
}

void TestAnAnswerAnswersTheOldestRequest() {
  ClientSession session = Welcomed({});
  CHECK(session.Request(PinRequest{"/a"}, 0).has_value());
  CHECK(session.Request(PinRequest{"/b"}, 0).has_value());
  CHECK(session.Received(Answer{.refused = std::nullopt, .list = {"/a"}}, 0));
  CHECK((session.Pinned() == List{"/a", "/b"}));
  CHECK(!session.Synced());
  CHECK(session.Received(Answer{.refused = std::nullopt, .list = {"/a", "/b"}},
                         0));
  CHECK(session.Synced());
}

void TestAReconnectIsAChangeOnlyWhenTheListDiffers() {
  ClientSession session = Welcomed({"/a"});
  session.Lost(0, Loss::kUnreachable);
  session.Connected(100);
  CHECK(session.Received(Welcome{.version = 1, .list = {"/a"}}, 100));
  CHECK(!session.TakeChange().has_value());
  session.Lost(200, Loss::kUnreachable);
  session.Connected(400);
  CHECK(session.Received(Welcome{.version = 1, .list = {"/b"}}, 400));
  CHECK((session.TakeChange() == std::optional<List>(List{"/b"})));
}

void TestTheListIsHeldWhileUnreachable() {
  ClientSession session = Welcomed({"/a"});
  session.Lost(0, Loss::kUnreachable);
  CHECK((session.Pinned() == List{"/a"}));
  CHECK(session.Request(PinRequest{"/b"}, 1).has_value());
  CHECK((session.Pinned() == List{"/a", "/b"}));
  CHECK(session.TakeSends().empty());
}

void TestWelcomeSendsEveryUnansweredRequestInOrder() {
  ClientSession session(kLead);
  CHECK(session.Request(PinRequest{"/a"}, 0).has_value());
  CHECK(session.Request(PinRequest{"/b"}, 0).has_value());
  session.Connected(0);
  CHECK(session.TakeSends().size() == 1);
  CHECK(session.Received(Welcome{.version = 1, .list = {"/x"}}, 0));
  CHECK(ArePins(RequestsIn(session.TakeSends()), {"/a", "/b"}));
  CHECK((session.Pinned() == List{"/x", "/a", "/b"}));
}

void TestARequestSentBeforeALossIsSentAgain() {
  ClientSession session = Welcomed({});
  CHECK(session.Request(PinRequest{"/c"}, 0).has_value());
  CHECK(RequestsIn(session.TakeSends()).size() == 1);
  session.Lost(5, Loss::kUnreachable);
  session.Connected(105);
  CHECK(session.Received(Welcome{.version = 1, .list = {}}, 105));
  CHECK(ArePins(RequestsIn(session.TakeSends()), {"/c"}));
}

void TestARequestMadeBeforeTheWelcomeIsSentOnce() {
  ClientSession session(kLead);
  session.Connected(0);
  static_cast<void>(session.TakeSends());
  CHECK(session.Request(PinRequest{"/a"}, 0).has_value());
  CHECK(session.TakeSends().empty());
  CHECK(session.Received(Welcome{.version = 1, .list = {}}, 0));
  CHECK(RequestsIn(session.TakeSends()).size() == 1);
}

void TestSyncedNeedsAListOnThisConnection() {
  ClientSession session(kLead);
  CHECK(!session.Synced());
  session.Connected(0);
  CHECK(!session.Synced());
  CHECK(session.Received(Welcome{.version = 1, .list = {}}, 0));
  CHECK(session.Synced());
  session.Lost(1, Loss::kUnreachable);
  CHECK(!session.Synced());
}

void TestSyncedNeedsEveryRequestAnswered() {
  ClientSession session = Welcomed({});
  CHECK(session.Request(PinRequest{"/a"}, 0).has_value());
  CHECK(!session.Synced());
  CHECK(session.Received(Answer{.refused = std::nullopt, .list = {"/a"}}, 0));
  CHECK(session.Synced());
}

void TestTheLineComesOnceWhenTheServiceIsFirstUnreachable() {
  ClientSession session(kLead);
  CHECK(!session.TakeLine().has_value());
  session.Lost(0, Loss::kUnreachable);
  CHECK((session.TakeLine() == std::optional<std::string>(kLine)));
  CHECK(!session.TakeLine().has_value());
  session.Lost(1, Loss::kUnreachable);
  CHECK(!session.TakeLine().has_value());
}

void TestABadMessageLosesTheConnectionWithNoLine() {
  ClientSession session = Welcomed({"/a"});
  session.Lost(0, Loss::kBadMessage);
  CHECK(!session.TakeLine().has_value());
  CHECK(!session.Synced());
  CHECK((session.Pinned() == List{"/a"}));
  session.Lost(1, Loss::kUnreachable);
  CHECK(session.TakeLine().has_value());
}

void TestAConnectIsWantedAtOnceThenAfterEachWait() {
  ClientSession session(kLead);
  CHECK(session.WantsConnect(0));
  session.Lost(1000, Loss::kUnreachable);
  CHECK(!session.WantsConnect(1099));
  CHECK(session.WantsConnect(1100));
  CHECK(session.Due() == std::optional<double>(1100));
  session.Lost(1100, Loss::kUnreachable);
  CHECK(session.Due() == std::optional<double>(1300));
  session.Connected(1300);
  CHECK(!session.WantsConnect(9999));
  CHECK(!session.Due().has_value());
}

void TestTheWaitsDoubleUpToTwoSecondsAndAWelcomeResetsThem() {
  ClientSession session(kLead);
  double now = 0;
  for (const double wait :
       {100.0, 200.0, 400.0, 800.0, 1600.0, 2000.0, 2000.0}) {
    session.Lost(now, Loss::kUnreachable);
    CHECK(session.Due() == std::optional<double>(now + wait));
    now += wait;
  }
  session.Connected(now);
  CHECK(session.Received(Welcome{.version = 1, .list = {}}, now));
  session.Lost(now, Loss::kUnreachable);
  CHECK(session.Due() == std::optional<double>(now + 100));
}

void TestAMessageOutOfTurnLosesTheConnection() {
  ClientSession answered = Welcomed({});
  CHECK(!answered.Received(Answer{.refused = std::nullopt, .list = {}}, 0));
  CHECK(!answered.Synced());
  CHECK(!answered.TakeLine().has_value());

  ClientSession twice = Welcomed({});
  CHECK(!twice.Received(Welcome{.version = 1, .list = {}}, 0));

  ClientSession early(kLead);
  early.Connected(0);
  CHECK(!early.Received(Changed{.list = {}}, 0));

  ClientSession refused(kLead);
  refused.Connected(0);
  CHECK(!refused.Received(VersionRefused{}, 0));

  ClientSession other(kLead);
  other.Connected(0);
  CHECK(!other.Received(Welcome{.version = 2, .list = {}}, 0));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestPinnedStartsEmptyAndShowsARequestAtOnce();
  TestRequestsApplyInOrder();
  TestARequestThatChangesNothingSaysSo();
  TestARefusedRequestSendsAndChangesNothing();
  TestAFullListRefusesAnotherPin();
  TestAWelcomedSessionSendsEachRequestAtOnce();
  TestConnectedSaysHelloFirst();
  TestTheFirstListIsAChange();
  TestAFirstEmptyListIsNoChange();
  TestAnotherClientsChangeIsReported();
  TestTheSessionsOwnRequestIsNoChange();
  TestAnAnswerThatMatchesIsNoChange();
  TestAnAnswerThatDiffersIsAChange();
  TestAnAnswerAnswersTheOldestRequest();
  TestAReconnectIsAChangeOnlyWhenTheListDiffers();
  TestTheListIsHeldWhileUnreachable();
  TestWelcomeSendsEveryUnansweredRequestInOrder();
  TestARequestSentBeforeALossIsSentAgain();
  TestARequestMadeBeforeTheWelcomeIsSentOnce();
  TestSyncedNeedsAListOnThisConnection();
  TestSyncedNeedsEveryRequestAnswered();
  TestTheLineComesOnceWhenTheServiceIsFirstUnreachable();
  TestABadMessageLosesTheConnectionWithNoLine();
  TestAConnectIsWantedAtOnceThenAfterEachWait();
  TestTheWaitsDoubleUpToTwoSecondsAndAWelcomeResetsThem();
  TestAMessageOutOfTurnLosesTheConnection();
  return check_status();
}
