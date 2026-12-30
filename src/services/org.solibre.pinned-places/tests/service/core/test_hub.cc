// Covers: pinned-folders R5, R6, R10, R13, R14, R15, R16, R17
//
// The Hub against a fake store and log: who is accepted, the `hello`, the
// requests in order with the answers and the `changed` they cause, and what
// ends a connection.
#include "service/core/hub.h"

#include <cstddef>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "core/pin_list.h"
#include "core/pin_types.h"
#include "core/wire.h"
#include "fakes.h"
#include "service/core/keeper.h"
#include "service/core/ports.h"

// The ids, uids and times are the spec's and the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::pinned_places::Answer;
using solibre::pinned_places::Changed;
using solibre::pinned_places::DecodeService;
using solibre::pinned_places::DropRequest;
using solibre::pinned_places::EncodeHello;
using solibre::pinned_places::EncodeRequest;
using solibre::pinned_places::EncodeWelcome;
using solibre::pinned_places::List;
using solibre::pinned_places::Packet;
using solibre::pinned_places::PinRequest;
using solibre::pinned_places::Refusal;
using solibre::pinned_places::UnpinRequest;
using solibre::pinned_places::Welcome;
using solibre::pinned_places::service::ConnId;
using solibre::pinned_places::service::Hub;
using solibre::pinned_places::service::Inbound;
using solibre::pinned_places::service::Keeper;
using solibre::pinned_places::service::Uid;
using solibre::pinned_places::testing::FakeLog;
using solibre::pinned_places::testing::FakeStore;

constexpr Uid kApp = 1000;

// The service as the edges find it.
struct Rig {
  FakeStore store;
  FakeLog log;
  Keeper keeper{store, log};
  Hub hub{keeper, log, kApp};
};

Inbound Of(const Packet &packet, bool control = false) {
  return {.bytes = packet, .truncated = false, .had_control = control};
}

// A list as one text.
std::string Joined(const List &list) {
  std::string text;
  for (const std::string &path : list) {
    text += (text.empty() ? "" : ",") + path;
  }
  return text;
}

// What `packet` says, as a short text.
std::string Describe(const Packet &packet) {
  const auto event = DecodeService(packet, false);
  if (!event) {
    return "undecodable";
  }
  if (const auto *welcome = std::get_if<Welcome>(&*event)) {
    return "welcome " + std::to_string(welcome->version) + " " +
           Joined(welcome->list);
  }
  if (const auto *answer = std::get_if<Answer>(&*event)) {
    if (!answer->refused.has_value()) {
      return "done " + Joined(answer->list);
    }
    const std::string why =
        *answer->refused == Refusal::kFull ? "full" : "invalid-path";
    return "refused " + why + " " + Joined(answer->list);
  }
  if (const auto *changed = std::get_if<Changed>(&*event)) {
    return "changed " + Joined(changed->list);
  }
  return "version-refused";
}

// Takes everything held for `conn`, as each packet's text.
std::vector<std::string> Drain(Rig &rig, ConnId conn) {
  std::vector<std::string> texts;
  while (const Packet *front = rig.hub.Front(conn)) {
    texts.push_back(Describe(*front));
    rig.hub.Pop(conn);
  }
  return texts;
}

// `conn`, of the app's uid, accepted, welcomed with the list, and its welcome
// taken.
void Join(Rig &rig, ConnId conn, double now = 0) {
  CHECK(rig.hub.Accepted(conn, kApp, now));
  rig.hub.Received(conn, Of(EncodeHello()), now);
  static_cast<void>(Drain(rig, conn));
  static_cast<void>(rig.hub.TakeDirty());
}

void Send(Rig &rig, ConnId conn, const solibre::pinned_places::Request &r) {
  rig.hub.Received(conn, Of(EncodeRequest(r)), 0);
}

using Texts = std::vector<std::string>;
using Ids = std::vector<ConnId>;

void TestUidZeroAndTheAppAreAcceptedAndNoOtherIs() {
  Rig rig;
  CHECK(rig.hub.Accepted(1, 0, 0));
  CHECK(rig.hub.Accepted(2, kApp, 0));
  CHECK(!rig.hub.Accepted(3, 77, 0));
  CHECK((rig.log.lines == Texts{"pinned-places-service: uid 77: refused"}));
}

void TestThe65thConnectionIsClosedAtOnce() {
  Rig rig;
  for (ConnId conn = 1; conn <= 64; ++conn) {
    CHECK(rig.hub.Accepted(conn, kApp, 0));
  }
  CHECK(!rig.hub.Accepted(65, kApp, 0));
  rig.hub.Closed(1);
  CHECK(rig.hub.Accepted(66, kApp, 0));
}

void TestHelloIsAnsweredWithTheHighestCommonVersionAndTheList() {
  Rig rig;
  rig.keeper.Load({"/a", "/b"});
  CHECK(rig.hub.Accepted(1, kApp, 0));
  rig.hub.Received(
      1, Of(EncodeHello(solibre::pinned_places::Hello{.low = 1, .high = 3})),
      0);
  CHECK((rig.hub.TakeDirty() == Ids{1}));
  CHECK((Drain(rig, 1) == Texts{"welcome 1 /a,/b"}));
  CHECK(rig.hub.TakeEnded().empty());
}

void TestAHelloOfNoCommonVersionIsRefusedAndEndedOnceSent() {
  Rig rig;
  CHECK(rig.hub.Accepted(1, kApp, 0));
  rig.hub.Received(
      1, Of(EncodeHello(solibre::pinned_places::Hello{.low = 2, .high = 5})),
      0);
  CHECK(rig.hub.TakeEnded().empty());
  CHECK((Drain(rig, 1) == Texts{"version-refused"}));
  CHECK((rig.hub.TakeEnded() == Ids{1}));
  CHECK(rig.log.lines.empty());
}

void TestAHelloBelowTheOnlyVersionIsRefusedToo() {
  Rig rig;
  CHECK(rig.hub.Accepted(1, kApp, 0));
  rig.hub.Received(
      1, Of(EncodeHello(solibre::pinned_places::Hello{.low = 0, .high = 0})),
      0);
  CHECK((Drain(rig, 1) == Texts{"version-refused"}));
  CHECK((rig.hub.TakeEnded() == Ids{1}));
}

// `conn` was ended with no reply and the line says why.
void ExpectEnded(Rig &rig, ConnId conn, const std::string &problem) {
  CHECK((rig.hub.TakeEnded() == Ids{conn}));
  CHECK(rig.hub.Front(conn) == nullptr);
  CHECK(!rig.log.lines.empty());
  if (!rig.log.lines.empty()) {
    CHECK(rig.log.lines.back() ==
          "pinned-places-service: uid 1000: ended the connection: " + problem);
  }
}

// `conn` was ended with no reply and the line says it was ended, whatever the
// codec's words for the problem.
void ExpectEndedAndLogged(Rig &rig, ConnId conn) {
  CHECK((rig.hub.TakeEnded() == Ids{conn}));
  CHECK(rig.hub.Front(conn) == nullptr);
  CHECK(rig.log.lines.size() == 1);
  if (!rig.log.lines.empty()) {
    CHECK(rig.log.lines.back().starts_with(
        "pinned-places-service: uid 1000: ended the connection: "));
  }
}

void TestAPacketThatDoesNotDecodeEndsTheConnection() {
  Rig rig;
  Join(rig, 1);
  rig.hub.Received(1, Of(Packet{static_cast<std::byte>(99)}), 0);
  ExpectEndedAndLogged(rig, 1);
}

void TestAMessageOfTheServicesKindEndsTheConnection() {
  Rig rig;
  Join(rig, 1);
  rig.hub.Received(1, Of(EncodeWelcome(1, {})), 0);
  ExpectEndedAndLogged(rig, 1);
}

void TestARequestBeforeHelloEndsTheConnection() {
  Rig rig;
  CHECK(rig.hub.Accepted(1, kApp, 0));
  Send(rig, 1, PinRequest{"/a"});
  ExpectEnded(rig, 1, "message before hello");
  CHECK(rig.store.stored.empty());
}

void TestASecondHelloEndsTheConnection() {
  Rig rig;
  Join(rig, 1);
  rig.hub.Received(1, Of(EncodeHello()), 0);
  ExpectEnded(rig, 1, "second hello");
}

void TestAPacketWithDescriptorsEndsTheConnection() {
  Rig rig;
  CHECK(rig.hub.Accepted(1, kApp, 0));
  rig.hub.Received(1, Of(EncodeHello(), true), 0);
  ExpectEndedAndLogged(rig, 1);
}

void TestATruncatedPacketEndsTheConnection() {
  Rig rig;
  Join(rig, 1);
  Inbound cut = Of(EncodeRequest(PinRequest{"/a"}));
  cut.truncated = true;
  rig.hub.Received(1, cut, 0);
  ExpectEnded(rig, 1, "message too long");
  CHECK(rig.store.stored.empty());
}

void TestNoHelloWithin5SecondsEndsTheConnection() {
  Rig rig;
  CHECK(rig.hub.Accepted(1, kApp, 100));
  CHECK(rig.hub.NextDue() == std::optional<double>(5100));
  rig.hub.Tick(5099);
  CHECK(rig.hub.TakeEnded().empty());
  rig.hub.Tick(5100);
  ExpectEnded(rig, 1, "no hello within 5 seconds");
  CHECK(!rig.hub.NextDue().has_value());
}

void TestAWelcomedConnectionHasNoDeadline() {
  Rig rig;
  Join(rig, 1);
  CHECK(!rig.hub.NextDue().has_value());
  rig.hub.Tick(100000);
  CHECK(rig.hub.TakeEnded().empty());
}

void TestARequestIsAnsweredWithTheListAsItThenIs() {
  Rig rig;
  Join(rig, 1);
  Send(rig, 1, PinRequest{"/a"});
  CHECK((rig.hub.TakeDirty() == Ids{1}));
  Send(rig, 1, PinRequest{"bad"});
  Send(rig, 1, UnpinRequest{"/a"});
  CHECK(
      (Drain(rig, 1) == Texts{"done /a", "refused invalid-path /a", "done "}));
  CHECK((rig.store.stored == std::vector<List>{List{"/a"}, List{}}));
}

void TestAFullListIsRefusedFull() {
  Rig rig;
  List full;
  for (int i = 0; i < 16; ++i) {
    full.push_back("/p" + std::to_string(i));
  }
  rig.keeper.Load(full);
  Join(rig, 1);
  Send(rig, 1, PinRequest{"/more"});
  const Texts got = Drain(rig, 1);
  CHECK(got.size() == 1);
  CHECK(got.front().rfind("refused full /p0,", 0) == 0);
}

void TestAChangeIsToldToEveryOtherWelcomedConnectionOnly() {
  Rig rig;
  Join(rig, 1);
  Join(rig, 2);
  CHECK(rig.hub.Accepted(3, kApp, 0));
  Send(rig, 1, PinRequest{"/a"});
  CHECK((Drain(rig, 1) == Texts{"done /a"}));
  CHECK((Drain(rig, 2) == Texts{"changed /a"}));
  CHECK(rig.hub.Front(3) == nullptr);
  CHECK((rig.hub.TakeDirty() == Ids{1, 2}));
}

void TestNoChangeSendsNoChanged() {
  Rig rig;
  rig.keeper.Load({"/a"});
  Join(rig, 1);
  Join(rig, 2);
  Send(rig, 1, PinRequest{"/a"});
  Send(rig, 1, UnpinRequest{"/zzz"});
  Send(rig, 1, DropRequest{"bad"});
  CHECK(Drain(rig, 1).size() == 3);
  CHECK(rig.hub.Front(2) == nullptr);
}

void TestTwoClientsPinsBothLandInTheOrderRead() {
  Rig rig;
  Join(rig, 1);
  Join(rig, 2);
  Send(rig, 1, PinRequest{"/a"});
  Send(rig, 2, PinRequest{"/b"});
  CHECK((Drain(rig, 1) == Texts{"done /a", "changed /a,/b"}));
  CHECK((Drain(rig, 2) == Texts{"changed /a", "done /a,/b"}));
  CHECK((rig.keeper.Current() == List{"/a", "/b"}));
}

void TestAChangedIsHeldBeforeTheNextRequestIsHandled() {
  Rig rig;
  Join(rig, 1);
  Join(rig, 2);
  Send(rig, 1, PinRequest{"/a"});
  CHECK(rig.hub.Front(2) != nullptr);
  CHECK((Describe(*rig.hub.Front(2)) == "changed /a"));
}

void TestAnOverfullOutboxEndsTheConnection() {
  Rig rig;
  Join(rig, 1);
  for (int i = 0; i < 64; ++i) {
    Send(rig, 1, UnpinRequest{"/x"});
  }
  CHECK(rig.hub.TakeEnded().empty());
  Send(rig, 1, UnpinRequest{"/x"});
  ExpectEnded(rig, 1, "more than 64 answers or 64 KiB held");
}

void TestAConnectionThatCannotBeSentToHoldsNothingAndIsStillRead() {
  Rig rig;
  Join(rig, 1);
  Join(rig, 2);
  Send(rig, 1, PinRequest{"/a"});
  rig.hub.SendFailed(1);
  CHECK(rig.hub.Front(1) == nullptr);
  Send(rig, 1, PinRequest{"/b"});
  Send(rig, 2, PinRequest{"/c"});
  CHECK(rig.hub.Front(1) == nullptr);
  CHECK((rig.keeper.Current() == List{"/a", "/b", "/c"}));
  CHECK(rig.hub.TakeEnded().empty());
}

void TestAClosedConnectionIsForgotten() {
  Rig rig;
  Join(rig, 1);
  Join(rig, 2);
  rig.hub.Closed(2);
  Send(rig, 1, PinRequest{"/a"});
  CHECK(rig.hub.Front(2) == nullptr);
  rig.hub.Received(2, Of(EncodeRequest(PinRequest{"/b"})), 0);
  CHECK((rig.keeper.Current() == List{"/a"}));
  CHECK(rig.log.lines.empty());
}

void TestAnEndedConnectionIsReadNoMore() {
  Rig rig;
  Join(rig, 1);
  rig.hub.Received(1, Of(EncodeHello()), 0);
  Send(rig, 1, PinRequest{"/a"});
  CHECK(rig.keeper.Current().empty());
}

void TestAStoredChangeIsToldToEveryWelcomedConnection() {
  Rig rig;
  Join(rig, 1);
  Join(rig, 2);
  CHECK(rig.hub.Accepted(3, kApp, 0));
  rig.hub.StoredChanged({"/h"});
  CHECK((Drain(rig, 1) == Texts{"changed /h"}));
  CHECK((Drain(rig, 2) == Texts{"changed /h"}));
  CHECK(rig.hub.Front(3) == nullptr);
  CHECK((rig.hub.TakeDirty() == Ids{1, 2}));
}

void TestAStoredListThatDoesNotDifferTellsNobody() {
  Rig rig;
  rig.keeper.Load({"/h"});
  Join(rig, 1);
  rig.hub.StoredChanged({"/h"});
  CHECK(rig.hub.Front(1) == nullptr);
  CHECK(rig.hub.TakeDirty().empty());
}

void TestAStoredBadListIsToldCleaned() {
  Rig rig;
  Join(rig, 1);
  rig.hub.StoredChanged({"/h", "x", "/h"});
  CHECK((Drain(rig, 1) == Texts{"changed /h"}));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestUidZeroAndTheAppAreAcceptedAndNoOtherIs();
  TestThe65thConnectionIsClosedAtOnce();
  TestHelloIsAnsweredWithTheHighestCommonVersionAndTheList();
  TestAHelloOfNoCommonVersionIsRefusedAndEndedOnceSent();
  TestAHelloBelowTheOnlyVersionIsRefusedToo();
  TestAPacketThatDoesNotDecodeEndsTheConnection();
  TestAMessageOfTheServicesKindEndsTheConnection();
  TestARequestBeforeHelloEndsTheConnection();
  TestASecondHelloEndsTheConnection();
  TestAPacketWithDescriptorsEndsTheConnection();
  TestATruncatedPacketEndsTheConnection();
  TestNoHelloWithin5SecondsEndsTheConnection();
  TestAWelcomedConnectionHasNoDeadline();
  TestARequestIsAnsweredWithTheListAsItThenIs();
  TestAFullListIsRefusedFull();
  TestAChangeIsToldToEveryOtherWelcomedConnectionOnly();
  TestNoChangeSendsNoChanged();
  TestTwoClientsPinsBothLandInTheOrderRead();
  TestAChangedIsHeldBeforeTheNextRequestIsHandled();
  TestAnOverfullOutboxEndsTheConnection();
  TestAConnectionThatCannotBeSentToHoldsNothingAndIsStillRead();
  TestAClosedConnectionIsForgotten();
  TestAnEndedConnectionIsReadNoMore();
  TestAStoredChangeIsToldToEveryWelcomedConnection();
  TestAStoredListThatDoesNotDifferTellsNobody();
  TestAStoredBadListIsToldCleaned();
  return check_status();
}
