// Covers: seat-helper-split R2, R4
//
// Paths put together from their parts with one slash between them.
#include "helper-common/sys/path_join.h"

#include "../../../../../../tests/support/check.h"

namespace {

using solibre::display::JoinPath;
using solibre::display::RelativeToRoot;

void TestPartsAreJoinedWithOneSlash() {
  CHECK(JoinPath({"a", "b", "c"}) == "a/b/c");
  CHECK(JoinPath({"a"}) == "a");
  CHECK(JoinPath({}).empty());
}

void TestSlashesAtTheJoinsAreNotDoubled() {
  CHECK(JoinPath({"a/", "b"}) == "a/b");
  CHECK(JoinPath({"a", "/b"}) == "a/b");
  CHECK(JoinPath({"a/", "/b/"}) == "a/b/");
}

void TestAnAbsoluteFirstPartStaysAbsolute() {
  CHECK(JoinPath({"/a", "b"}) == "/a/b");
}

void TestEmptyPartsAreSkipped() {
  CHECK(JoinPath({"", "a", "", "b"}) == "a/b");
  CHECK(JoinPath({"", ""}).empty());
}

void TestTheRootIsTakenOffToReadBeneathIt() {
  CHECK(RelativeToRoot("/a/b") == "a/b");
  CHECK(RelativeToRoot("///a") == "a");
  CHECK(RelativeToRoot("a/b") == "a/b");
  CHECK(RelativeToRoot("/").empty());
  CHECK(RelativeToRoot("").empty());
}

}  // namespace

int main() {
  TestPartsAreJoinedWithOneSlash();
  TestSlashesAtTheJoinsAreNotDoubled();
  TestAnAbsoluteFirstPartStaysAbsolute();
  TestEmptyPartsAreSkipped();
  TestTheRootIsTakenOffToReadBeneathIt();
  return check_status();
}
