// Covers: gui-toolchain R18
//
// Resolving a syspath over a fake link reader, and the path helpers beside it.
#include <cerrno>
#include <string>
#include <string_view>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../fake_links.h"
#include "core/syspath.h"

namespace {

using solibre::udev::FakeLinks;
using solibre::udev::JoinPath;
using solibre::udev::LastComponent;
using solibre::udev::ResolveSyspath;
using solibre::udev::SplitPath;

constexpr std::string_view kRoot = "/virtual/kernel";

// Fills in a tree with devices/a, devices/b/c and a class folder.
void AddTree(FakeLinks &fake) {
  fake.AddEntries(
      {"devices", "devices/a", "devices/b", "devices/b/c", "class"});
}

// The resolved path of `path` under the root, or "errno N".
std::string Resolve(std::string_view path, const FakeLinks &fake) {
  const auto resolved = ResolveSyspath(path, kRoot, fake);
  return resolved ? *resolved : "errno " + std::to_string(resolved.error());
}

std::string Einval() { return "errno " + std::to_string(EINVAL); }

void TestPathUnderTheRoot() {
  FakeLinks fake;
  AddTree(fake);
  CHECK(Resolve("/virtual/kernel/devices/a", fake) == "devices/a");
  CHECK(Resolve("/virtual/kernel/devices/b/c", fake) == "devices/b/c");
}

void TestPathUnderTheAlias() {
  FakeLinks fake;
  AddTree(fake);
  CHECK(Resolve("/sys/devices/a", fake) == "devices/a");
}

void TestTheRootAndTheAliasAreTheEmptyPath() {
  FakeLinks fake;
  AddTree(fake);
  CHECK(Resolve("/virtual/kernel", fake).empty());
  CHECK(Resolve("/virtual/kernel/", fake).empty());
  CHECK(Resolve("/sys", fake).empty());
}

void TestRepeatedAndTrailingSlashesAreIgnored() {
  FakeLinks fake;
  AddTree(fake);
  CHECK(Resolve("/virtual/kernel//devices///a/", fake) == "devices/a");
}

void TestAPathOutsideTheRootIsInvalid() {
  FakeLinks fake;
  AddTree(fake);
  CHECK(Resolve("/etc/passwd", fake) == Einval());
  CHECK(Resolve("devices/a", fake) == Einval());
  CHECK(Resolve("", fake) == Einval());
  CHECK(Resolve("/", fake) == Einval());
}

void TestARootNameIsNotAPrefixOfALongerName() {
  FakeLinks fake;
  AddTree(fake);
  CHECK(Resolve("/virtual/kernelx/devices/a", fake) == Einval());
  CHECK(Resolve("/sysx/devices/a", fake) == Einval());
}

void TestDotsAreDropped() {
  FakeLinks fake;
  AddTree(fake);
  CHECK(Resolve("/virtual/kernel/devices/./a", fake) == "devices/a");
}

void TestDotDotStaysInsideTheRoot() {
  FakeLinks fake;
  AddTree(fake);
  CHECK(Resolve("/virtual/kernel/devices/b/../a", fake) == "devices/a");
  CHECK(Resolve("/virtual/kernel/devices/..", fake).empty());
}

void TestDotDotOutOfTheRootIsInvalid() {
  FakeLinks fake;
  AddTree(fake);
  CHECK(Resolve("/virtual/kernel/..", fake) == Einval());
  CHECK(Resolve("/virtual/kernel/devices/../../x", fake) == Einval());
  CHECK(Resolve("/sys/../x", fake) == Einval());
}

void TestMissingEntriesAreLeftToTheCaller() {
  FakeLinks fake;
  AddTree(fake);
  CHECK(Resolve("/virtual/kernel/devices/none", fake) == "devices/none");
  CHECK(Resolve("/virtual/kernel/devices/none/../a", fake) == "devices/a");
}

void TestARelativeLinkIsFollowed() {
  FakeLinks fake;
  AddTree(fake);
  fake.AddLinks({{"class/x", "../devices/a"}});
  CHECK(Resolve("/virtual/kernel/class/x", fake) == "devices/a");
}

void TestALinkInTheMiddleOfAPathIsFollowed() {
  FakeLinks fake;
  AddTree(fake);
  fake.AddLinks({{"class/x", "../devices/b"}});
  CHECK(Resolve("/virtual/kernel/class/x/c", fake) == "devices/b/c");
}

void TestAChainOfLinksIsFollowed() {
  FakeLinks fake;
  AddTree(fake);
  fake.AddLinks({{"class/x", "y"}, {"class/y", "../devices/a"}});
  CHECK(Resolve("/virtual/kernel/class/x", fake) == "devices/a");
}

void TestAnAbsoluteLinkUnderTheRootOrTheAliasIsFollowed() {
  FakeLinks fake;
  AddTree(fake);
  fake.AddLinks({{"class/x", "/virtual/kernel/devices/a"},
                 {"class/y", "/sys/devices/b"}});
  CHECK(Resolve("/virtual/kernel/class/x", fake) == "devices/a");
  CHECK(Resolve("/virtual/kernel/class/y", fake) == "devices/b");
}

void TestALinkOutOfTheRootIsInvalid() {
  FakeLinks fake;
  AddTree(fake);
  fake.AddLinks({{"class/x", "/etc"}, {"class/y", "../../outside"}});
  CHECK(Resolve("/virtual/kernel/class/x", fake) == Einval());
  CHECK(Resolve("/virtual/kernel/class/y", fake) == Einval());
}

void TestALinkLoopIsInvalid() {
  FakeLinks fake;
  AddTree(fake);
  fake.AddLinks({{"class/x", "y"}, {"class/y", "x"}, {"class/self", "self"}});
  CHECK(Resolve("/virtual/kernel/class/x", fake) == Einval());
  CHECK(Resolve("/virtual/kernel/class/self", fake) == Einval());
}

// Resolves class/l1 beneath a chain of `count` links, class/l1 to
// class/l<count>, the last to devices/a.
std::string ResolveChain(int count) {
  FakeLinks fake;
  AddTree(fake);
  for (int i = 1; i < count; ++i) {
    fake.AddLinks(
        {{"class/l" + std::to_string(i), "l" + std::to_string(i + 1)}});
  }
  fake.AddLinks({{"class/l" + std::to_string(count), "../devices/a"}});
  return Resolve("/virtual/kernel/class/l1", fake);
}

void TestFortyLinksAreFollowedButNotFortyOne() {
  CHECK(ResolveChain(40) == "devices/a");
  CHECK(ResolveChain(41) == Einval());
}

void TestAReadErrorIsInvalid() {
  FakeLinks fake;
  AddTree(fake);
  fake.AddFailure("devices/b", EACCES);
  CHECK(Resolve("/virtual/kernel/devices/b/c", fake) == Einval());
}

void TestSplitPathGivesTheNonEmptyComponents() {
  const std::vector<std::string_view> parts = SplitPath("/a//b/c/");
  CHECK(parts.size() == 3);
  CHECK(parts[0] == "a" && parts[1] == "b" && parts[2] == "c");
  CHECK(SplitPath("").empty());
  CHECK(SplitPath("///").empty());
  CHECK(SplitPath("one").size() == 1);
}

void TestJoinPathPutsOneSlashBetweenComponents() {
  CHECK(JoinPath({"a", "b", "c"}) == "a/b/c");
  CHECK(JoinPath({"a"}) == "a");
  CHECK(JoinPath({}).empty());
}

void TestLastComponentIsTheNameAfterTheLastSlash() {
  CHECK(LastComponent("/devices/b/c") == "c");
  CHECK(LastComponent("/devices/b/c/") == "c");
  CHECK(LastComponent("c") == "c");
  CHECK(LastComponent("/").empty());
  CHECK(LastComponent("").empty());
}

}  // namespace

int main() {
  TestPathUnderTheRoot();
  TestPathUnderTheAlias();
  TestTheRootAndTheAliasAreTheEmptyPath();
  TestRepeatedAndTrailingSlashesAreIgnored();
  TestAPathOutsideTheRootIsInvalid();
  TestARootNameIsNotAPrefixOfALongerName();
  TestDotsAreDropped();
  TestDotDotStaysInsideTheRoot();
  TestDotDotOutOfTheRootIsInvalid();
  TestMissingEntriesAreLeftToTheCaller();
  TestARelativeLinkIsFollowed();
  TestALinkInTheMiddleOfAPathIsFollowed();
  TestAChainOfLinksIsFollowed();
  TestAnAbsoluteLinkUnderTheRootOrTheAliasIsFollowed();
  TestALinkOutOfTheRootIsInvalid();
  TestALinkLoopIsInvalid();
  TestFortyLinksAreFollowedButNotFortyOne();
  TestAReadErrorIsInvalid();
  TestSplitPathGivesTheNonEmptyComponents();
  TestJoinPathPutsOneSlashBetweenComponents();
  TestLastComponentIsTheNameAfterTheLastSlash();
  return check_status();
}
