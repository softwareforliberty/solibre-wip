// Covers: pinned-folders R9, R12, R13, R15, R16, R19, R11
//
// The service's lines, word for word.
#include "service/core/messages.h"

#include <string>

#include "../../../../../../tests/support/check.h"

// The numbers are test data.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace messages = solibre::pinned_places::service::messages;

void TestEachLineBeginsWithTheServicesName() {
  CHECK(std::string(messages::kCannotKeepLead) ==
        "pinned-places-service: cannot keep the pinned folders: ");
  CHECK(messages::Dropped(3) ==
        "pinned-places-service: dropped 3 stored pins that break the rules");
  CHECK(messages::Refused(1234) == "pinned-places-service: uid 1234: refused");
  CHECK(messages::Ended(7, "second hello") ==
        "pinned-places-service: uid 7: ended the connection: second hello");
}

void TestTheFatalLinesNameWhatFailed() {
  CHECK(messages::CannotCreate("/x/socket", "Is a directory") ==
        "pinned-places-service: cannot create /x/socket: Is a directory");
  CHECK(messages::Usage() ==
        "pinned-places-service: usage: pinned-places-service");
  CHECK(messages::Fatal("epoll_wait", "Bad file descriptor") ==
        "pinned-places-service: epoll_wait: Bad file descriptor");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestEachLineBeginsWithTheServicesName();
  TestTheFatalLinesNameWhatFailed();
  return check_status();
}
