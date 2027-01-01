// Covers: files-app R3, R7, R20; file-libraries R15; files-whole-filesystem R6
//
// The pieces of a path that Files' operations name: the folder it is in, its
// own name, and a path made of the two.
#include <solibre/file-operations/path_text.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

namespace {

using solibre::fileoperations::AtOrBelow;
using solibre::fileoperations::BaseName;
using solibre::fileoperations::Below;
using solibre::fileoperations::IsPlain;
using solibre::fileoperations::IsRoot;
using solibre::fileoperations::IsRootOrPlain;
using solibre::fileoperations::Join;
using solibre::fileoperations::Parent;
using solibre::testing::Expect;

void TestParentIsTheFolderTheEntryIsIn() {
  Expect(Parent("/users/user/notes.txt") == "/users/user");
  Expect(Parent("/users") == "/");
  Expect(Parent("/") == "/");
  Expect(Parent("name").empty());
}

void TestBaseNameIsTheLastSegment() {
  Expect(BaseName("/users/user/notes.txt") == "notes.txt");
  Expect(BaseName("/users") == "users");
  Expect(BaseName("name") == "name");
  Expect(BaseName("/").empty());
}

void TestJoinMakesTheEntrysPath() {
  Expect(Join("/users/user", "notes.txt") == "/users/user/notes.txt");
  Expect(Join("/", "users") == "/users");
}

void TestAtOrBelowTakesWholeSegmentsOnly() {
  Expect(AtOrBelow("/a/b", "/a/b"));
  Expect(AtOrBelow("/a/b/c", "/a/b"));
  Expect(!AtOrBelow("/a/bc", "/a/b"));
  Expect(!AtOrBelow("/a", "/a/b"));
  Expect(AtOrBelow("/a", "/"));
}

void TestBelowIsAtOrBelowButNotTheFolderItself() {
  Expect(Below("/a/b/c", "/a/b"));
  Expect(!Below("/a/b", "/a/b"));
  Expect(!Below("/a/bc", "/a/b"));
  Expect(Below("/a", "/"));
}

void TestAPlainPathIsAbsoluteWithNoEmptyDotOrDotDotSegment() {
  Expect(IsPlain("/a"));
  Expect(IsPlain("/a/b c/..d/e."));
  Expect(!IsPlain("a/b"));
  Expect(!IsPlain(""));
  Expect(!IsPlain("/"));
  Expect(!IsPlain("/a/"));
  Expect(!IsPlain("//a"));
  Expect(!IsPlain("/a//b"));
  Expect(!IsPlain("/a/./b"));
  Expect(!IsPlain("/a/.."));
}

void TestTheRootIsAPathFilesMayShowBesideThePlainOnes() {
  Expect(IsRootOrPlain("/"));
  Expect(IsRootOrPlain("/system/current"));
  Expect(IsRootOrPlain("/users/user"));
  Expect(!IsRootOrPlain(""));
  Expect(!IsRootOrPlain("a/b"));
  Expect(!IsRootOrPlain("//"));
  Expect(!IsRootOrPlain("/a/./b"));
  Expect(!IsRootOrPlain("/a/../b"));
  Expect(!IsRootOrPlain("/a/"));
}

void TestOnlyASingleSlashIsTheRoot() {
  Expect(IsRoot("/"));
  Expect(!IsRoot(""));
  Expect(!IsRoot("//"));
  Expect(!IsRoot("/a"));
  Expect(!IsRoot("a"));
}

}  // namespace

int main() {
  TestOnlyASingleSlashIsTheRoot();
  TestParentIsTheFolderTheEntryIsIn();
  TestBaseNameIsTheLastSegment();
  TestJoinMakesTheEntrysPath();
  TestAtOrBelowTakesWholeSegmentsOnly();
  TestBelowIsAtOrBelowButNotTheFolderItself();
  TestAPlainPathIsAbsoluteWithNoEmptyDotOrDotDotSegment();
  TestTheRootIsAPathFilesMayShowBesideThePlainOnes();
  return check_status();
}
