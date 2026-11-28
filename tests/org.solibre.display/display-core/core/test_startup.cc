// Covers: scene-workers R20; desktop R32, Startup file
//
// The startup file's nodes and the order and times the apps start in.
#include "core/startup.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../../../support/check.h"
#include "../../../support/cxx/expect.h"

// The times are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::ReadStartupFile;
using solibre::display::StartupEntry;
using solibre::display::StartupQueue;
using solibre::testing::Expect;

using Kind = StartupEntry::Kind;

StartupEntry Client(std::string title) {
  return StartupEntry{Kind::kTestClient, std::move(title)};
}

std::vector<StartupEntry> Clients(std::vector<std::string> titles) {
  std::vector<StartupEntry> entries;
  entries.reserve(titles.size());
  for (std::string &title : titles) {
    entries.push_back(Client(std::move(title)));
  }
  return entries;
}

std::string Problem(std::string_view text) {
  const auto read = ReadStartupFile(text);
  Expect(!read.has_value());
  return read ? std::string() : read.error();
}

void TestTheQueueKnowsEachEntry() {
  const StartupQueue queue(Clients({"One", "Two"}));
  Expect(queue.At(0) != nullptr && queue.At(0)->text == "One");
  Expect(queue.At(0)->kind == Kind::kTestClient);
  Expect(queue.At(1) != nullptr && queue.At(1)->text == "Two");
  Expect(queue.At(2) == nullptr);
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
  Expect(read && read->size() == 2 && read->at(0).text == "One" &&
         read->at(1).text == "Two");
  Expect(read && read->at(0).kind == Kind::kTestClient);
}

// Covers: desktop R32
void TestTheDesktopNodeNamesTheDesktopWithNoText() {
  const auto read = ReadStartupFile("desktop\n");
  Expect(read.has_value() && read->size() == 1);
  Expect(read && read->at(0).kind == Kind::kDesktop);
  Expect(read && read->at(0).text.empty());
}

// Covers: desktop Startup file
void TestAnAppNodeNamesTheAppByItsId() {
  const auto read = ReadStartupFile("app \"org.solibre.files\"\n");
  Expect(read.has_value() && read->size() == 1);
  Expect(read && read->at(0).kind == Kind::kApp);
  Expect(read && read->at(0).text == "org.solibre.files");
}

// Covers: desktop Startup file
void TestTheNodesMayComeInAnyOrderAndEachOfAKindIsTakenOnce() {
  const auto read = ReadStartupFile(
      "test-client \"One\"\napp \"a.b\"\ndesktop\napp \"c.d\"\n"
      "test-client \"One\"\n");
  Expect(read.has_value() && read->size() == 5);
  Expect(read && read->at(0).kind == Kind::kTestClient);
  Expect(read && read->at(1).kind == Kind::kApp && read->at(1).text == "a.b");
  Expect(read && read->at(2).kind == Kind::kDesktop);
  Expect(read && read->at(3).kind == Kind::kApp && read->at(3).text == "c.d");
  Expect(read && read->at(4).kind == Kind::kTestClient);
}

// Covers: desktop Startup file
void TestTheDesktopAndEachAppIdAreTakenOnceAndCountInTheEightNodes() {
  const std::string invalid = "invalid startup file";
  Expect(Problem("desktop\ndesktop\n") == invalid);
  Expect(Problem("app \"a.b\"\napp \"a.b\"\n") == invalid);
  std::string text = "desktop\n";
  for (int index = 0; index < 7; ++index) {
    text += "app \"a." + std::to_string(index) + "\"\n";
  }
  Expect(ReadStartupFile(text).has_value());
  Expect(Problem(text + "test-client \"t\"\n") == invalid);
}

// Covers: desktop Startup file
void TestADesktopOrAnAppNodeWithAnyOtherShapeMakesTheFileInvalid() {
  const std::string invalid = "invalid startup file";
  Expect(Problem("desktop \"x\"") == invalid);
  Expect(Problem("desktop key=\"b\"") == invalid);
  Expect(Problem("desktop {\n}") == invalid);
  Expect(Problem("(t)desktop") == invalid);
  Expect(Problem("app \"\"") == invalid);
  Expect(Problem("app") == invalid);
  Expect(Problem(R"(app "a.b" "x")") == invalid);
  Expect(Problem(R"(app "a.b" key="b")") == invalid);
  Expect(Problem("app \"a.b\" {\n}") == invalid);
  Expect(Problem("app (t)\"a.b\"") == invalid);
  Expect(Problem("(t)app \"a.b\"") == invalid);
  Expect(Problem("app 5") == invalid);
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
  StartupQueue queue(Clients({"A", "B", "C"}));
  const auto first = queue.Next(100);
  Expect(first.has_value() && first->index == 0 && first->entry.text == "A");
  Expect(!queue.Next(101).has_value());
  Expect(queue.NextDeadline() == 5100);
  queue.FirstWindowShown();
  const auto second = queue.Next(200);
  Expect(second.has_value() && second->index == 1 && second->entry.text == "B");
  Expect(!queue.Next(201).has_value());
}

void TestAClientThatShowsNoWindowIsFollowedAfterFiveSeconds() {
  StartupQueue queue(Clients({"A", "B"}));
  Expect(queue.Next(0).has_value());
  Expect(!queue.Next(4999).has_value());
  const auto second = queue.Next(5000);
  Expect(second.has_value() && second->entry.text == "B");
  // Nothing is left, so no time is waited for.
  Expect(!queue.NextDeadline().has_value());
  Expect(!queue.Next(99999).has_value());
}

void TestNoDeadlineBeforeTheFirstStartOrOnceTheLastShowedAWindow() {
  StartupQueue queue(Clients({"A", "B"}));
  Expect(!queue.NextDeadline().has_value());
  Expect(queue.Next(0).has_value());
  queue.FirstWindowShown();
  Expect(!queue.NextDeadline().has_value());
  StartupQueue none(std::vector<StartupEntry>{});
  Expect(!none.Next(0).has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheQueueKnowsEachEntry();
  TestAMissingFileNamesNoClient();
  TestAnEmptyFileNamesNoClient();
  TestEachNodeNamesAClientInOrder();
  TestTheDesktopNodeNamesTheDesktopWithNoText();
  TestAnAppNodeNamesTheAppByItsId();
  TestTheNodesMayComeInAnyOrderAndEachOfAKindIsTakenOnce();
  TestTheDesktopAndEachAppIdAreTakenOnceAndCountInTheEightNodes();
  TestADesktopOrAnAppNodeWithAnyOtherShapeMakesTheFileInvalid();
  TestATitleOfOneToSixtyFourBytesIsTaken();
  TestEightClientsAreTheMost();
  TestAnythingElseMakesTheFileInvalid();
  TestATextThatIsNotKdlGivesTheParsersMessage();
  TestTheFirstClientStartsAtOnceAndEachNextWhenTheLastShowsAWindow();
  TestAClientThatShowsNoWindowIsFollowedAfterFiveSeconds();
  TestNoDeadlineBeforeTheFirstStartOrOnceTheLastShowedAWindow();
  return check_status();
}
