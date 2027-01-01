// Covers: desktop R54, R56; files-app R23, R27, R33; file-libraries R1;
// files-whole-filesystem R11, R14
//
// The entries of a real folder, read with no symlink followed: each kind, the
// modified time and mode of each, the stop after 10,001 entries counted before
// any filter, a folder that can't be read, the count of a folder's entries,
// the clock and the home and Trash folders' paths.
#include <solibre/file-operations/system.h>

#include <fcntl.h>
#include <grp.h>
#include <sys/stat.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <expected>
#include <filesystem>
#include <map>
#include <optional>
#include <print>
#include <string>
#include <vector>

#include <solibre/file-operations/ports.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/child_process.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/scratch_tree.h"

// The counts are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::fileoperations::Entry;
using solibre::fileoperations::HomeFolder;
using solibre::fileoperations::Kind;
using solibre::fileoperations::kMostEntries;
using solibre::fileoperations::SysClock;
using solibre::fileoperations::SysFolders;
using solibre::fileoperations::TrashFolder;
using solibre::testing::Expect;
using solibre::testing::RunInChild;
namespace fs = std::filesystem;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;

using Result = std::expected<std::vector<Entry>, int>;

// The entries by name, so a test reads one without the file system's order.
std::map<std::string, Entry> ByName(const Result &result) {
  std::map<std::string, Entry> named;
  if (result) {
    for (const Entry &entry : *result) {
      named[entry.name] = entry;
    }
  }
  return named;
}

// The entry of that name, or a blank one, so a missing entry fails the checks
// on it rather than ending the test.
Entry Named(const std::map<std::string, Entry> &named,
            const std::string &name) {
  const auto found = named.find(name);
  return found == named.end() ? Entry{.name = "missing"} : found->second;
}

void TestEachKindOfEntryIsTold(const ScratchTree &tree) {
  tree.File("a.txt");
  tree.Dir("folder");
  tree.Fifo("fifo");
  tree.Link("to-folder", "folder");
  tree.Link("to-file", "a.txt");
  tree.Link("dangling", "nowhere");
  SysFolders folders;

  const auto named = ByName(folders.Read(tree.Root()));

  Expect(named.size() == 6);
  Expect(Named(named, "a.txt").kind == Kind::kDocument);
  Expect(Named(named, "a.txt").size == 1);
  Expect(Named(named, "folder").kind == Kind::kFolder);
  Expect(Named(named, "fifo").kind == Kind::kOther);
  // A link is a link, never followed, whatever it points to.
  Expect(Named(named, "to-folder").kind == Kind::kLink);
  Expect(Named(named, "to-file").kind == Kind::kLink);
  Expect(Named(named, "dangling").kind == Kind::kLink);
}

void TestDotNamesAreGivenButNotDotAndDotDot(const ScratchTree &tree) {
  tree.File(".hidden");
  tree.File("shown");
  SysFolders folders;

  const auto named = ByName(folders.Read(tree.Root()));

  Expect(named.size() == 2);
  Expect(named.count(".hidden") == 1);
  Expect(!named.contains("."));
  Expect(!named.contains(".."));
}

void TestAnEmptyFolderGivesNoEntries(const ScratchTree &tree) {
  tree.Dir("empty");
  SysFolders folders;

  const Result result = folders.Read(tree.Root() + "/empty");

  Expect(result.has_value());
  Expect(result && result->empty());
}

// Makes `count` files, every tenth with a dot name.
void MakeFiles(const ScratchTree &tree, std::size_t count) {
  for (std::size_t each = 0; each < count; ++each) {
    tree.File((each % 10 == 0 ? ".f" : "f") + std::to_string(each));
  }
}

void TestExactly10000EntriesAreAllGiven(const ScratchTree &tree) {
  MakeFiles(tree, kMostEntries);
  SysFolders folders;

  const Result result = folders.Read(tree.Root());

  Expect(result && result->size() == kMostEntries);
}

void TestItStopsAfter10001EntriesCountedBeforeAnyFilter(
    const ScratchTree &tree) {
  MakeFiles(tree, kMostEntries + 100);
  SysFolders folders;

  const Result result = folders.Read(tree.Root());

  // One more than the cap, dot names among them, not 10,000 shown names.
  Expect(result && result->size() == kMostEntries + 1);
}

void TestAMissingFolderGivesItsErrno(const ScratchTree &tree) {
  SysFolders folders;

  const Result result = folders.Read(tree.Root() + "/missing");

  Expect(!result.has_value());
  Expect(!result && result.error() == ENOENT);
}

void TestADocumentIsNotAFolder(const ScratchTree &tree) {
  tree.File("a.txt");
  SysFolders folders;

  const Result result = folders.Read(tree.Root() + "/a.txt");

  Expect(!result && result.error() == ENOTDIR);
}

void TestALinkToAFolderIsNotFollowed(const ScratchTree &tree) {
  tree.Dir("folder");
  tree.File("folder/inside");
  tree.Link("to-folder", "folder");
  SysFolders folders;

  const Result result = folders.Read(tree.Root() + "/to-folder");

  Expect(!result.has_value());
  Expect(!result && result.error() == ENOTDIR);
}

// Sets the modified time of the entry at `path`, a link's own when it is one.
void SetModified(const std::string &path, std::int64_t seconds) {
  const std::array<timespec, 2> times{
      timespec{.tv_sec = seconds, .tv_nsec = 0},
      timespec{.tv_sec = seconds, .tv_nsec = 0}};
  ::utimensat(AT_FDCWD, path.c_str(), times.data(), AT_SYMLINK_NOFOLLOW);
}

void TestAnEntrysModifiedTimeAndModeAreItsOwn(const ScratchTree &tree) {
  tree.File("a.txt");
  tree.Dir("folder");
  tree.SetMode("a.txt", std::filesystem::perms::owner_read |
                            std::filesystem::perms::owner_write |
                            std::filesystem::perms::group_read);
  tree.SetMode("folder", std::filesystem::perms::owner_all |
                             std::filesystem::perms::group_read |
                             std::filesystem::perms::group_exec);
  SetModified(tree.Root() + "/a.txt", 1797240605);
  SetModified(tree.Root() + "/folder", 1000000000);
  SysFolders folders;

  const auto named = ByName(folders.Read(tree.Root()));

  Expect(Named(named, "a.txt").modified ==
         std::optional<std::int64_t>(1797240605));
  Expect(Named(named, "a.txt").mode == 0640);
  Expect(Named(named, "folder").modified ==
         std::optional<std::int64_t>(1000000000));
  Expect(Named(named, "folder").mode == 0750);
}

void TestALinksModifiedTimeIsItsOwnNotItsTargets(const ScratchTree &tree) {
  tree.File("target");
  tree.Link("to-target", "target");
  SetModified(tree.Root() + "/target", 1797240605);
  SetModified(tree.Root() + "/to-target", 1234567890);
  SysFolders folders;

  const auto named = ByName(folders.Read(tree.Root()));

  Expect(Named(named, "to-target").modified ==
         std::optional<std::int64_t>(1234567890));
  Expect(Named(named, "target").modified ==
         std::optional<std::int64_t>(1797240605));
}

void TestCountGivesTheEntriesWithoutDotNamesOrWithThem(
    const ScratchTree &tree) {
  tree.File("a");
  tree.File("b");
  tree.File(".h");
  tree.Dir("d");
  SysFolders folders;

  const auto shown = folders.Count(tree.Root(), false, kMostEntries);
  const auto all = folders.Count(tree.Root(), true, kMostEntries);

  Expect(shown == std::expected<std::size_t, int>(3));
  Expect(all == std::expected<std::size_t, int>(4));
}

void TestCountOfAnEmptyFolderIsZero(const ScratchTree &tree) {
  tree.Dir("empty");
  SysFolders folders;

  Expect(folders.Count(tree.Root() + "/empty", true, kMostEntries) ==
         std::expected<std::size_t, int>(0));
}

void TestCountStopsAtTheLimitPlusOne(const ScratchTree &tree) {
  MakeFiles(tree, 12);
  SysFolders folders;

  Expect(folders.Count(tree.Root(), true, 5) ==
         std::expected<std::size_t, int>(6));
  Expect(folders.Count(tree.Root(), true, 12) ==
         std::expected<std::size_t, int>(12));
  Expect(folders.Count(tree.Root(), true, 0) ==
         std::expected<std::size_t, int>(1));
}

void TestCountOfTheBiggestFolderStopsAfterTheCap(const ScratchTree &tree) {
  MakeFiles(tree, kMostEntries + 100);
  SysFolders folders;

  Expect(folders.Count(tree.Root(), true, kMostEntries) ==
         std::expected<std::size_t, int>(kMostEntries + 1));
}

void TestCountOfAFolderThatCantBeReadGivesItsErrno(const ScratchTree &tree) {
  tree.File("a.txt");
  tree.Dir("folder");
  tree.Link("to-folder", "folder");
  SysFolders folders;

  Expect(folders.Count(tree.Root() + "/missing", true, 10) ==
         std::unexpected(ENOENT));
  Expect(folders.Count(tree.Root() + "/a.txt", true, 10) ==
         std::unexpected(ENOTDIR));
  Expect(folders.Count(tree.Root() + "/to-folder", true, 10) ==
         std::unexpected(ENOTDIR));
}

void TestAScratchFolderIsWritable(const ScratchTree &tree) {
  SysFolders folders;

  Expect(folders.Writable(tree.Root()));
}

void TestAMissingPathOrADocumentIsNotWritable(const ScratchTree &tree) {
  tree.File("a.txt");
  SysFolders folders;

  Expect(!folders.Writable(tree.Root() + "/missing"));
  Expect(!folders.Writable(tree.Root() + "/a.txt"));
}

void TestAFolderWithNoWritePermissionIsNotWritable(const ScratchTree &tree) {
  tree.Dir("open");
  tree.Dir("ro");
  tree.SetMode("ro", fs::perms::owner_read | fs::perms::owner_exec |
                         fs::perms::group_read | fs::perms::group_exec |
                         fs::perms::others_read | fs::perms::others_exec);
  SysFolders folders;
  if (::geteuid() != 0) {
    Expect(folders.Writable(tree.Root() + "/open"));
    Expect(!folders.Writable(tree.Root() + "/ro"));
    return;
  }
  // Root writes anywhere, so ask as nobody, in a child of its own: it gives
  // the folders away, goes into the tree and drops, as org.solibre.init's
  // tests do, then names the folders relative to the tree.
  const std::string root = tree.Root();
  // The child's exit status says which step failed; 0 is success.
  constexpr int kChownFailed = 2;
  constexpr int kChdirFailed = 3;
  constexpr int kDropFailed = 4;
  constexpr int kOpenNotWritable = 5;
  constexpr int kRoWritable = 6;
  const int status = RunInChild([&] {
    constexpr unsigned kNobody = 65534;
    for (const char *folder : {"open", "ro"}) {
      // The tree is the test's own, so no one moves it under the call.
      // flawfinder: ignore
      if (::chown((root + "/" + folder).c_str(), kNobody, kNobody) != 0) {
        return kChownFailed;
      }
    }
    if (::chdir(root.c_str()) != 0) {
      return kChdirFailed;
    }
    if (::setgroups(0, nullptr) != 0 || ::setgid(kNobody) != 0 ||
        ::setuid(kNobody) != 0) {
      return kDropFailed;
    }
    if (!folders.Writable("open")) {
      return kOpenNotWritable;
    }
    return folders.Writable("ro") ? kRoWritable : 0;
  });

  if (status != 0) {
    std::println(stderr, "nobody child exited {}", status);
  }
  Expect(status == 0);
}

void TestTheStepsTimeNeverGoesBackAndTheTimeOfDayIsNow(
    const ScratchTree &tree) {
  static_cast<void>(tree);
  const SysClock clock;

  const std::uint64_t before = clock.Steady();
  const std::uint64_t after = clock.Steady();
  const auto now = static_cast<std::int64_t>(std::time(nullptr));

  Expect(before <= after);
  Expect(clock.Utc() >= now - 5 && clock.Utc() <= now + 5);
}

// The monotonic clock in milliseconds, as the C++ library reads it.
std::uint64_t LibraryMilliseconds() {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::steady_clock::now().time_since_epoch())
          .count());
}

void TestTheStepsTimeIsTheMonotonicClockInMilliseconds(
    const ScratchTree &tree) {
  static_cast<void>(tree);
  const SysClock clock;

  const std::uint64_t low = LibraryMilliseconds();
  const std::uint64_t steady = clock.Steady();
  const std::uint64_t high = LibraryMilliseconds();

  Expect(steady >= low && steady <= high);
}

void TestAFolderOpenedOnDescriptorZeroIsRead(const ScratchTree &tree) {
  tree.File("a.txt");
  SysFolders folders;
  const int saved = ::dup(0);
  ::close(0);

  const auto read = folders.Read(tree.Root());

  ::dup2(saved, 0);
  ::close(saved);
  Expect(read.has_value());
}

void TestTheTrashFolderIsInTheHomeFoldersLibrary(const ScratchTree &tree) {
  static_cast<void>(tree);

  Expect(TrashFolder() ==
         std::string("/users/") + SOLIBRE_BUILT_IN_USER + "/library/trash");
}

void TestTheHomeFolderIsUsersAndTheBuiltInUser(const ScratchTree &tree) {
  static_cast<void>(tree);

  Expect(HomeFolder() == std::string("/users/") + SOLIBRE_BUILT_IN_USER);
}

void TestResolveFollowsLinksAndGivesTheRealPathOfAFolder(
    const ScratchTree &tree) {
  tree.File("real/a");
  tree.Link("door", "real");
  SysFolders folders;

  const auto resolved = folders.Resolve(tree.Root() + "/door");

  Expect(resolved.has_value() &&
         resolved->path == fs::canonical(tree.Root() + "/real").string() &&
         resolved->folder);
}

void TestResolveTellsADocumentFromAFolder(const ScratchTree &tree) {
  tree.File("real/a");
  tree.Link("page", "real/a");
  SysFolders folders;

  const auto document = folders.Resolve(tree.Root() + "/page");

  Expect(document.has_value() &&
         document->path == fs::canonical(tree.Root() + "/real/a").string() &&
         !document->folder);
}

void TestResolveOfAPathThatIsNotThereGivesItsErrno(const ScratchTree &tree) {
  SysFolders folders;

  const auto missing = folders.Resolve(tree.Root() + "/nope");

  Expect(!missing && missing.error() == ENOENT);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  RunTreeCases(argc, argv,
               {TestEachKindOfEntryIsTold,
                TestDotNamesAreGivenButNotDotAndDotDot,
                TestAnEmptyFolderGivesNoEntries,
                TestExactly10000EntriesAreAllGiven,
                TestItStopsAfter10001EntriesCountedBeforeAnyFilter,
                TestAMissingFolderGivesItsErrno,
                TestADocumentIsNotAFolder,
                TestALinkToAFolderIsNotFollowed,
                TestAnEntrysModifiedTimeAndModeAreItsOwn,
                TestALinksModifiedTimeIsItsOwnNotItsTargets,
                TestCountGivesTheEntriesWithoutDotNamesOrWithThem,
                TestCountOfAnEmptyFolderIsZero,
                TestCountStopsAtTheLimitPlusOne,
                TestCountOfTheBiggestFolderStopsAfterTheCap,
                TestCountOfAFolderThatCantBeReadGivesItsErrno,
                TestAScratchFolderIsWritable,
                TestAMissingPathOrADocumentIsNotWritable,
                TestAFolderWithNoWritePermissionIsNotWritable,
                TestTheStepsTimeNeverGoesBackAndTheTimeOfDayIsNow,
                TestTheStepsTimeIsTheMonotonicClockInMilliseconds,
                TestAFolderOpenedOnDescriptorZeroIsRead,
                TestTheTrashFolderIsInTheHomeFoldersLibrary,
                TestTheHomeFolderIsUsersAndTheBuiltInUser,
                TestResolveFollowsLinksAndGivesTheRealPathOfAFolder,
                TestResolveTellsADocumentFromAFolder,
                TestResolveOfAPathThatIsNotThereGivesItsErrno});
  return check_status();
}
