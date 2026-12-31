// Covers: scene-workers R23, R5
//
// The worker's side of R23: which of the app's packets are decoded before it
// has joined, the version a `hello` agrees, and the `join` that has to follow
// a `hello` at once.
#include "core/app_session.h"

#include <cstdint>
#include <optional>
#include <string>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "protocol/app.h"

// The numbers are session numbers and versions of the cases.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::AppSession;
using solibre::display::protocol::app::FromApp;
using solibre::display::protocol::app::MessageId;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;

constexpr std::uint32_t kSession = 4;

// What the session says of a message: `consumed`, `scene` or its problem.
std::string Says(AppSession &session, const FromApp &message) {
  const auto step = session.OnMessage(message);
  if (!step) {
    return step.error();
  }
  return *step == AppSession::Step::kScene ? "scene" : "consumed";
}

FromApp Hello(std::uint16_t low = 13, std::uint16_t high = 13) {
  return app::Hello{.min_version = low, .max_version = high};
}
FromApp Join(std::uint32_t session = kSession) { return app::Join{session}; }

void TestOnlyHelloAndJoinAreDecodedBeforeTheJoin() {
  AppSession session(kSession);
  Expect(session.Decodes(MessageId::kHello));
  Expect(session.Decodes(MessageId::kJoin));
  Expect(!session.Decodes(MessageId::kCreateWindow));
  Expect(!session.Decodes(MessageId::kCommit));
  Expect(!session.Decodes(MessageId::kSetSurface));
  // A first byte that is no message is skipped as any other.
  Expect(!session.Decodes(std::nullopt));
}

void TestEveryPacketIsDecodedOnceTheAppHasJoined() {
  AppSession session(kSession);
  Expect(Says(session, Hello()) == "consumed");
  Expect(Says(session, Join()) == "consumed");
  Expect(session.Joined());
  Expect(session.Decodes(MessageId::kCreateWindow));
  Expect(session.Decodes(MessageId::kHello));
  // The decoder rejects what is no message, which is a protocol error.
  Expect(session.Decodes(std::nullopt));
}

void TestAHelloAgreesTheVersionAndTheJoinAfterItJoins() {
  AppSession session(kSession);
  Expect(!session.Joined());
  Expect(Says(session, Hello(1, 13)) == "consumed");
  Expect(!session.Joined());
  Expect(Says(session, Join()) == "consumed");
  Expect(session.Joined());
  // The highest version both speak: the interface's is 13.
  Expect(session.Version() == 13);
}

void TestAHelloWithNoCommonVersionIsAProblem() {
  AppSession session(kSession);
  Expect(Says(session, Hello(14, 15)) == "no common version");
  Expect(!session.Joined());
}

void TestAMatchingJoinNotJustAfterAHelloIsAProblem() {
  AppSession fresh(kSession);
  Expect(Says(fresh, Join()) == "join is not just after a hello");
  Expect(!fresh.Joined());
}

void TestASkippedPacketBetweenTheHelloAndTheJoinEndsJustAfterAHello() {
  AppSession session(kSession);
  Expect(Says(session, Hello()) == "consumed");
  Expect(!session.Decodes(MessageId::kCreateWindow));
  Expect(Says(session, Join()) == "join is not just after a hello");
}

void TestAJoinWithAnotherNumberIsSkippedAndEndsJustAfterAHello() {
  AppSession session(kSession);
  Expect(Says(session, Hello()) == "consumed");
  Expect(Says(session, Join(kSession + 1)) == "consumed");
  Expect(!session.Joined());
  // The matching one now follows no hello.
  Expect(Says(session, Join()) == "join is not just after a hello");
  // A hello makes the next join fine again.
  Expect(Says(session, Hello()) == "consumed");
  Expect(Says(session, Join()) == "consumed");
  Expect(session.Joined());
}

void TestAJoinForAnotherSessionBeforeAnyHelloIsSkippedToo() {
  AppSession session(kSession);
  Expect(Says(session, Join(kSession - 1)) == "consumed");
  Expect(!session.Joined());
}

void TestTheVersionIsTheOneOfTheHelloJustBeforeTheJoin() {
  AppSession session(kSession);
  Expect(Says(session, Hello(13, 13)) == "consumed");
  Expect(Says(session, Hello(1, 13)) == "consumed");
  Expect(Says(session, Join()) == "consumed");
  Expect(session.Version() == 13);
}

void TestAMessageForTheSceneIsPassedOnAfterTheJoin() {
  AppSession session(kSession);
  Expect(Says(session, Hello()) == "consumed");
  Expect(Says(session, Join()) == "consumed");
  Expect(Says(session, app::Commit{}) == "scene");
  Expect(Says(session, Hello()) == "scene");
  Expect(Says(session, Join()) == "scene");
}

void TestAMessageForTheSceneBeforeTheJoinIsSkippedAsADecodedOne() {
  AppSession session(kSession);
  Expect(Says(session, Hello()) == "consumed");
  Expect(Says(session, app::Commit{}) == "consumed");
  Expect(Says(session, Join()) == "join is not just after a hello");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestOnlyHelloAndJoinAreDecodedBeforeTheJoin();
  TestEveryPacketIsDecodedOnceTheAppHasJoined();
  TestAHelloAgreesTheVersionAndTheJoinAfterItJoins();
  TestAHelloWithNoCommonVersionIsAProblem();
  TestAMatchingJoinNotJustAfterAHelloIsAProblem();
  TestASkippedPacketBetweenTheHelloAndTheJoinEndsJustAfterAHello();
  TestAJoinWithAnotherNumberIsSkippedAndEndsJustAfterAHello();
  TestAJoinForAnotherSessionBeforeAnyHelloIsSkippedToo();
  TestTheVersionIsTheOneOfTheHelloJustBeforeTheJoin();
  TestAMessageForTheSceneIsPassedOnAfterTheJoin();
  TestAMessageForTheSceneBeforeTheJoinIsSkippedAsADecodedOne();
  return check_status();
}
