// Covers: scene-workers R20
//
// The startup file's nodes and the order and times the test clients start in.
#include "core/startup.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "../../../support/check.h"
#include "../../../support/cxx/expect.h"

// The times are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::ReadStartupFile;
using solibre::display::StartupQueue;
using solibre::testing::Expect;

std::string Problem(std::string_view text) {
  const auto read = ReadStartupFile(text);
  Expect(!read.has_value());
  return read ? std::string() : read.error();
}

void TestTheQueueKnowsTheTitleOfEachEntry() {
  const StartupQueue queue({"One", "Two"});
  Expect(queue.Title(0) != nullptr && *queue.Title(0) == "One");
  Expect(queue.Title(1) != nullptr && *queue.Title(1) == "Two");
  Expect(queue.Title(2) == nullptr);
}

void TestAMissingFileNamesNoClient() {
  const auto read = ReadStartupFile(std::nullopt);
  Expect(read.has_value() && read->empty());
}

void TestAnEmptyFileNamesNoClient() {
  const auto read = ReadStartupFile("");
  Expect(read.has_value() && read->empty());
}

void TestEachNodeNamesAClientInOrder() {
  const auto read =
      ReadStartupFile("test-client \"One\"\ntest-client \"Two\"\n");
  Expect(read.has_value());
  Expect(read && *read == std::vector<std::string>{"One", "Two"});
}

void TestATitleOfOneToSixtyFourBytesIsTaken() {
  const std::string longest(64, 'x');
  const auto read = ReadStartupFile("test-client \"" + longest + "\"");
  Expect(read.has_value() && read->size() == 1);
  Expect(Problem("test-client \"" + longest + "x\"") == "invalid startup file");
  Expect(Problem("test-client \"\"") == "invalid startup file");
}

void TestEightClientsAreTheMost() {
  std::string text;
  for (int index = 0; index < 8; ++index) {
    text += "test-client \"t\"\n";
  }
  Expect(ReadStartupFile(text).has_value());
  Expect(Problem(text + "test-client \"t\"\n") == "invalid startup file");
}

void TestAnythingElseMakesTheFileInvalid() {
  const std::string invalid = "invalid startup file";
  Expect(Problem("other \"t\"") == invalid);
  Expect(Problem("test-client") == invalid);
  Expect(Problem(R"(test-client "a" "b")") == invalid);
  Expect(Problem(R"(test-client "a" key="b")") == invalid);
  Expect(Problem(R"(test-client "a" {)"
                 "\n}") == invalid);
  Expect(Problem("test-client (t)\"a\"") == invalid);
  Expect(Problem("(t)test-client \"a\"") == invalid);
  Expect(Problem("test-client 5") == invalid);
}

void TestATextThatIsNotKdlGivesTheParsersMessage() {
  const std::string problem = Problem("test-client \"a");
  Expect(!problem.empty());
  Expect(problem != "invalid startup file");
  Expect(problem.find(':') != std::string::npos);
}

void TestTheFirstClientStartsAtOnceAndEachNextWhenTheLastShowsAWindow() {
  StartupQueue queue({"A", "B", "C"});
  const auto first = queue.Next(100);
  Expect(first.has_value() && first->index == 0 && first->title == "A");
  Expect(!queue.Next(101).has_value());
  Expect(queue.NextDeadline() == 5100);
  queue.FirstWindowShown();
  const auto second = queue.Next(200);
  Expect(second.has_value() && second->index == 1 && second->title == "B");
  Expect(!queue.Next(201).has_value());
}

void TestAClientThatShowsNoWindowIsFollowedAfterFiveSeconds() {
  StartupQueue queue({"A", "B"});
  Expect(queue.Next(0).has_value());
  Expect(!queue.Next(4999).has_value());
  const auto second = queue.Next(5000);
  Expect(second.has_value() && second->title == "B");
  // Nothing is left, so no time is waited for.
  Expect(!queue.NextDeadline().has_value());
  Expect(!queue.Next(99999).has_value());
}

void TestNoDeadlineBeforeTheFirstStartOrOnceTheLastShowedAWindow() {
  StartupQueue queue({"A", "B"});
  Expect(!queue.NextDeadline().has_value());
  Expect(queue.Next(0).has_value());
  queue.FirstWindowShown();
  Expect(!queue.NextDeadline().has_value());
  StartupQueue none(std::vector<std::string>{});
  Expect(!none.Next(0).has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheQueueKnowsTheTitleOfEachEntry();
  TestAMissingFileNamesNoClient();
  TestAnEmptyFileNamesNoClient();
  TestEachNodeNamesAClientInOrder();
  TestATitleOfOneToSixtyFourBytesIsTaken();
  TestEightClientsAreTheMost();
  TestAnythingElseMakesTheFileInvalid();
  TestATextThatIsNotKdlGivesTheParsersMessage();
  TestTheFirstClientStartsAtOnceAndEachNextWhenTheLastShowsAWindow();
  TestAClientThatShowsNoWindowIsFollowedAfterFiveSeconds();
  TestNoDeadlineBeforeTheFirstStartOrOnceTheLastShowedAWindow();
  return check_status();
}
