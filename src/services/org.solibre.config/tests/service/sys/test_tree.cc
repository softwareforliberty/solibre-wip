// Covers: config-service R22, R24, R28, R76
//
// The walk from a scope root's descriptor: the entries it makes, fixes, moves
// aside and replaces, and the descriptor-only reads under it, over scratch
// trees run as root.
#include "service/sys/tree.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/child_process.h"
#include "../../../../../../tests/support/cxx/failed_with.h"
#include "../../../../../../tests/support/cxx/scratch_tree.h"
#include "../core/fakes.h"
#include "files.h"
#include "kit/unique_fd.h"
#include "service/core/layout.h"
#include "service/core/ports.h"
#include "service/core/repair.h"
#include "service/sys/copy.h"

// The modes, ids and counts below are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace fs = std::filesystem;

using solibre::config::Address;
using solibre::config::ChangeMode;
using solibre::config::ForEachEntry;
using solibre::config::Layout;
using solibre::config::Missing;
using solibre::config::MoveAsideEntry;
using solibre::config::MovedAside;
using solibre::config::OpenFolder;
using solibre::config::OpenRegular;
using solibre::config::Owner;
using solibre::config::Prepared;
using solibre::config::ReadAtMost;
using solibre::config::RegularFile;
using solibre::config::Stamp;
using solibre::config::ToStamp;
using solibre::config::Tree;
using solibre::config::testing::Chmod;
using solibre::config::testing::Chown;
using solibre::config::testing::Exists;
using solibre::config::testing::FailedWith;
using solibre::config::testing::FakeLog;
using solibre::config::testing::Holds;
using solibre::config::testing::Mode;
using solibre::config::testing::OpenDir;
using solibre::config::testing::Put;
using solibre::config::testing::Slurp;
using solibre::config::testing::StampIn;
using solibre::config::testing::Starting;
using solibre::config::testing::Stat;
using solibre::kit::UniqueFd;
using solibre::testing::FailedWith;
using solibre::testing::RunInChild;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;

constexpr uid_t kForeign = 4242;

// The first of some names, or a name that exists nowhere.
std::string First(const std::vector<std::string> &names) {
  return names.empty() ? std::string("?") : names.front();
}

std::int64_t SizeOf(const std::expected<RegularFile, int> &file) {
  return file.has_value() ? static_cast<std::int64_t>(file->info.st_size) : -1;
}

// Whether a file can be made in the folder the descriptor is.
bool CanCreateIn(
    const std::expected<UniqueFd, solibre::config::FileFailure> &folder) {
  if (!folder.has_value()) {
    return false;
  }
  // openat is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const int fd = ::openat(folder->Get(), "probe", O_CREAT | O_WRONLY, 0600);
  const UniqueFd made(fd);
  return made.Valid();
}

Address Config() {
  Address address;
  address.app = "org.example";
  address.version = 1;
  address.name = "settings";
  return address;
}

// The walk over a tree's `edition` folder as the scope root, run as the
// test's own user.
struct Rig : solibre::config::testing::EditionFolders {
  explicit Rig(const ScratchTree &tree)
      : EditionFolders(tree.Root()),
        walk(layout, solibre::config::ProcessOwner(),
             solibre::config::testing::DisplayIsReserved, log) {}

  [[nodiscard]] std::expected<UniqueFd, solibre::config::FileFailure> Folders()
      const {
    const UniqueFd top = OpenDir(root);
    return walk.EnsureFolders(top.Get(), Config());
  }

  [[nodiscard]] std::expected<Prepared, solibre::config::FileFailure> File()
      const {
    const UniqueFd version = OpenDir(root / "org.example/1");
    return walk.EnsureFile(version.Get(), Config());
  }

  // The members are the tests' to read.
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  FakeLog log;
  Tree walk;
  // NOLINTEND(misc-non-private-member-variables-in-classes)
};

void TestToStampGivesWhatFstatFound(const ScratchTree &tree) {
  Put(fs::path(tree.Root()) / "f", "hello");
  const struct stat info = Stat(fs::path(tree.Root()) / "f");
  const Stamp stamp = ToStamp(info);
  CHECK(stamp.dev == info.st_dev);
  CHECK(stamp.ino == info.st_ino);
  CHECK(stamp.size == 5);
  CHECK(stamp.mtime_ns ==
        static_cast<std::int64_t>(info.st_mtim.tv_sec) * 1'000'000'000 +
            info.st_mtim.tv_nsec);
  CHECK(stamp.ctime_ns ==
        static_cast<std::int64_t>(info.st_ctim.tv_sec) * 1'000'000'000 +
            info.st_ctim.tv_nsec);
}

void TestTheProcessOwnerIsTheEffectiveUserAndGroup(
    const ScratchTree & /*tree*/) {
  const Owner owner = solibre::config::ProcessOwner();
  CHECK(owner.uid == ::geteuid());
  CHECK(owner.gid == ::getegid());
}

void TestAFolderOpensButALinkOrAFileDoesNot(const ScratchTree &tree) {
  const fs::path root = tree.Root();
  tree.Dir("real");
  tree.Link("link", "real");
  tree.File("file");
  const UniqueFd top = OpenDir(root);
  CHECK(OpenFolder(top.Get(), "real").has_value());
  CHECK(!OpenFolder(top.Get(), "link").has_value());
  CHECK(!OpenFolder(top.Get(), "file").has_value());
  CHECK(FailedWith(OpenFolder(top.Get(), "missing"), ENOENT));
}

void TestARegularFileOpensAndAnythingElseIsUnreadable(const ScratchTree &tree) {
  const fs::path root = tree.Root();
  Put(root / "file", "hello");
  tree.Fifo("pipe");
  tree.Link("link", "file");
  tree.Dir("folder");
  const UniqueFd top = OpenDir(root);
  const auto file = OpenRegular(top.Get(), "file");
  CHECK(file.has_value());
  CHECK(file.has_value());
  CHECK(SizeOf(file) == 5);
  // A FIFO is refused at once, with no wait for a writer.
  CHECK(FailedWith(OpenRegular(top.Get(), "pipe"), EINVAL));
  CHECK(FailedWith(OpenRegular(top.Get(), "folder"), EINVAL));
  CHECK(!OpenRegular(top.Get(), "link").has_value());
  CHECK(FailedWith(OpenRegular(top.Get(), "missing"), ENOENT));
}

void TestAFileSwappedAfterTheWalkIsUnreadable(const ScratchTree &tree) {
  const fs::path root = tree.Root();
  Put(root / "file", "first");
  const UniqueFd top = OpenDir(root);
  const Stamp walked = ToStamp(Stat(root / "file"));
  CHECK(OpenRegular(top.Get(), "file", walked).has_value());
  // Another regular file under the name.
  fs::remove(root / "file");
  Put(root / "file", "second");
  Put(root / "other", "o");
  CHECK(FailedWith(OpenRegular(top.Get(), "other", walked), ENOENT));
  // A FIFO under the name.
  fs::remove(root / "file");
  tree.Fifo("file");
  CHECK(FailedWith(OpenRegular(top.Get(), "file", walked), EINVAL));
}

void TestReadAtMostStopsOneByteOverTheLimit(const ScratchTree &tree) {
  const fs::path root = tree.Root();
  Put(root / "ten", "0123456789");
  Put(root / "four", "0123");
  Put(root / "empty", "");
  const UniqueFd top = OpenDir(root);
  const auto read = [&top](const char *name, std::size_t limit) {
    const auto file = OpenRegular(top.Get(), name);
    return file.has_value() ? ReadAtMost(file->fd.Get(), limit).value_or("?")
                            : std::string("!");
  };
  CHECK(read("ten", 4) == "01234");
  CHECK(read("four", 4) == "0123");
  CHECK(read("empty", 4).empty());
  CHECK(read("ten", 100) == "0123456789");
  CHECK(!ReadAtMost(-1, 4).has_value());
}

void TestAModeIsGivenToAFileTheCallerCannotOpen(const ScratchTree &tree) {
  const fs::path root = tree.Root();
  Put(root / "file", "x");
  Chmod(root / "file", 0000);
  Put(root / "target", "t");
  Chmod(root / "target", 0600);
  tree.Link("link", "target");
  const UniqueFd top = OpenDir(root);
  CHECK(ChangeMode(top.Get(), "file", 0644).has_value());
  CHECK(Mode(root / "file") == 0644);
  CHECK(FailedWith(ChangeMode(top.Get(), "missing", 0644), ENOENT));
  // A link is never followed: what it points to keeps its mode.
  const auto linked = ChangeMode(top.Get(), "link", 0777);
  static_cast<void>(linked);
  CHECK(Mode(root / "target") == 0600);
}

void TestEntriesAreVisitedOneAtATimeUntilVisitStops(const ScratchTree &tree) {
  const fs::path root = tree.Root();
  for (const char *name : {"a", "b", "c"}) {
    Put(root / "d" / name, "x");
  }
  const UniqueFd folder = OpenDir(root / "d");
  std::set<std::string> seen;
  ForEachEntry(folder.Get(), [&seen](const std::string &name) {
    seen.insert(name);
    return true;
  });
  CHECK(seen == (std::set<std::string>{"a", "b", "c"}));
  int visits = 0;
  ForEachEntry(folder.Get(), [&visits](const std::string &) {
    ++visits;
    return false;
  });
  CHECK(visits == 1);
}

// Makes the settings file hold the number `round`, and moves it aside.
std::string MoveSettingsAside(const fs::path &root, const UniqueFd &folder,
                              int round) {
  Put(root / "d/settings.kdl", std::to_string(round));
  return MoveAsideEntry(folder.Get(), "settings.kdl").value_or("?");
}

void TestAMovedAsideEntryHasTheNameAndTheContent(const ScratchTree &tree) {
  const fs::path root = tree.Root();
  tree.Dir("d");
  const UniqueFd folder = OpenDir(root / "d");
  const std::string moved = MoveSettingsAside(root, folder, 7);
  CHECK(moved.starts_with("settings.kdl.broken-"));
  CHECK(!Exists(root / "d/settings.kdl"));
  CHECK(Slurp(root / "d" / moved) == "7");
}

void TestAMovedAsideEntryKeepsTheNewestThreeCopies(const ScratchTree &tree) {
  const fs::path root = tree.Root();
  Put(root / "d/neighbour.new", "n");
  Put(root / "d/settings.kdlx.broken-20200101T000000Z", "other");
  const UniqueFd folder = OpenDir(root / "d");
  for (int round = 0; round < 5; ++round) {
    static_cast<void>(MoveSettingsAside(root, folder, round));
  }
  CHECK(Starting(root / "d", "settings.kdl.broken-").size() == 3);
  // What is not a copy of this name is no copy of it.
  CHECK(Exists(root / "d/neighbour.new"));
  CHECK(Exists(root / "d/settings.kdlx.broken-20200101T000000Z"));
}

void TestMovingAMissingEntryAsideFails(const ScratchTree &tree) {
  tree.Dir("d");
  const UniqueFd folder = OpenDir(fs::path(tree.Root()) / "d");
  CHECK(FailedWith(MoveAsideEntry(folder.Get(), "gone"), ENOENT));
}

void TestMissingFoldersAreMadeWith0755(const ScratchTree &tree) {
  const Rig rig(tree);
  const auto version = rig.Folders();
  CHECK(version.has_value());
  CHECK(Mode(rig.root / "org.example") == 0755);
  CHECK(Mode(rig.root / "org.example/1") == 0755);
  CHECK(Stat(rig.root / "org.example/1").st_uid == ::geteuid());
  CHECK(rig.log.lines.empty());
  // The descriptor is the version folder's: a file made through it lands there.
  CHECK(version.has_value());
  CHECK(CanCreateIn(version));
  CHECK(Exists(rig.root / "org.example/1/probe"));
}

void TestAFolderWithTheWrongModeIsFixedSilently(const ScratchTree &tree) {
  const Rig rig(tree);
  tree.Dir("edition/org.example/1");
  Chmod(rig.root / "org.example", 0700);
  Chmod(rig.root / "org.example/1", 0777);
  CHECK(rig.Folders().has_value());
  CHECK(Mode(rig.root / "org.example") == 0755);
  CHECK(Mode(rig.root / "org.example/1") == 0755);
  CHECK(rig.log.lines.empty());
}

void TestAFileWhereAFolderShouldBeIsMovedAsideAndLogged(
    const ScratchTree &tree) {
  const Rig rig(tree);
  Put(rig.root / "org.example", "not a folder");
  CHECK(rig.Folders().has_value());
  CHECK(fs::is_directory(rig.root / "org.example/1"));
  const auto copies = Starting(rig.root, "org.example.broken-");
  CHECK(copies.size() == 1);
  CHECK(Slurp(rig.root / First(copies)) == "not a folder");
  CHECK(rig.log.Count("org.example: not a folder; moved to") == 1);
}

void TestALinkWhereAFolderShouldBeIsMovedAsideNotFollowed(
    const ScratchTree &tree) {
  const Rig rig(tree);
  Put(rig.root / "../elsewhere/1/kept", "k");
  fs::create_directories(rig.root);
  fs::create_directory_symlink("../elsewhere", rig.root / "org.example");
  CHECK(rig.Folders().has_value());
  CHECK(fs::is_directory(rig.root / "org.example/1"));
  CHECK(!Exists(rig.root / "org.example/1/kept"));
  CHECK(Exists(rig.root / "../elsewhere/1/kept"));
  CHECK(!Exists(rig.root / "../elsewhere/1/probe"));
  CHECK(Starting(rig.root, "org.example.broken-").size() == 1);
}

void TestAFolderAnotherUidOwnsIsReplacedByACopy(const ScratchTree &tree) {
  const Rig rig(tree);
  Put(rig.root / "org.example/1/settings.kdl", "mine");
  Put(rig.root / "org.example/2/other.kdl", "o");
  Chown(rig.root / "org.example", kForeign, kForeign);
  Chown(rig.root / "org.example/1/settings.kdl", kForeign, kForeign);
  CHECK(rig.Folders().has_value());
  CHECK(Stat(rig.root / "org.example").st_uid == ::geteuid());
  CHECK(Slurp(rig.root / "org.example/1/settings.kdl") == "mine");
  CHECK(Slurp(rig.root / "org.example/2/other.kdl") == "o");
  CHECK(Stat(rig.root / "org.example/1/settings.kdl").st_uid == ::geteuid());
}

void TestTheReplacedFolderIsMovedAsideWholeAndLogged(const ScratchTree &tree) {
  const Rig rig(tree);
  Put(rig.root / "org.example/1/settings.kdl", "mine");
  tree.Link("edition/org.example/link", "1");
  Chown(rig.root / "org.example", kForeign, kForeign);
  CHECK(rig.Folders().has_value());
  // A link isn't copied.
  CHECK(!Exists(rig.root / "org.example/link"));
  const auto old = Starting(rig.root, "org.example.broken-");
  CHECK(old.size() == 1);
  CHECK(Stat(rig.root / First(old)).st_uid == kForeign);
  CHECK(Exists(rig.root / First(old) / "link"));
  CHECK(rig.log.Count("org.example: owned by 4242:4242; moved to") == 1);
}

void TestAReservedAppFolderAnotherUidOwnsIsLeftAsItIs(const ScratchTree &tree) {
  const Rig rig(tree);
  tree.Dir("edition/org.solibre.display");
  Chown(rig.root / "org.solibre.display", kForeign, kForeign);
  Address address = Config();
  address.app = "org.solibre.display";
  const UniqueFd top = OpenDir(rig.root);
  CHECK(rig.walk.EnsureFolders(top.Get(), address).has_value());
  CHECK(Stat(rig.root / "org.solibre.display").st_uid == kForeign);
  CHECK(Starting(rig.root, "org.solibre.display.broken-").empty());
  CHECK(rig.log.lines.empty());
}

void TestALeftoverStagingFolderOfAnyKindIsRemovedAndANeighbourIsNot(
    const ScratchTree &tree) {
  const Rig rig(tree);
  Put(rig.root / "org.example.Copy/1/x.kdl", "leftover");
  Put(rig.root / "org.example.new/1/x.kdl", "another app's");
  Put(rig.root / "org.example/1.Copy", "a file");
  fs::create_directory_symlink("../..", rig.root / "org.example/1.Copy2");
  CHECK(rig.Folders().has_value());
  CHECK(!Exists(rig.root / "org.example.Copy"));
  CHECK(!Exists(rig.root / "org.example/1.Copy"));
  CHECK(Exists(rig.root / "org.example/1.Copy2"));
  CHECK(Slurp(rig.root / "org.example.new/1/x.kdl") == "another app's");
}

void TestAStagingNameStillTakenFailsTheWalkAndKeepsTheOldFolder(
    const ScratchTree &tree) {
  const Rig rig(tree);
  Put(rig.root / "org.example/1/settings.kdl", "mine");
  Chown(rig.root / "org.example", kForeign, kForeign);
  // A remnant the removal's depth can't take keeps the staging name taken.
  fs::path deep = rig.root / "org.example.Copy";
  for (int level = 0; level < solibre::config::kRemoveDepth + 2; ++level) {
    deep /= "d";
  }
  Put(deep / "leaf", "x");
  CHECK(FailedWith(rig.Folders(), EEXIST));
  CHECK(Stat(rig.root / "org.example").st_uid == kForeign);
  CHECK(Slurp(rig.root / "org.example/1/settings.kdl") == "mine");
}

void TestAMissingFileIsMissing(const ScratchTree &tree) {
  const Rig rig(tree);
  CHECK(rig.Folders().has_value());
  const auto prepared = rig.File();
  CHECK(Holds<Missing>(prepared));
}

void TestAFileAsItShouldBeGivesItsStamp(const ScratchTree &tree) {
  const Rig rig(tree);
  CHECK(rig.Folders().has_value());
  const fs::path file = rig.root / "org.example/1/settings.kdl";
  Put(file, "hello");
  Chmod(file, 0644);
  const auto prepared = rig.File();
  CHECK(Holds<Stamp>(prepared));
  CHECK(StampIn(prepared) == ToStamp(Stat(file)));
  CHECK(rig.log.lines.empty());
}

void TestAFileWithTheWrongModeIsFixedEvenAtMode0000(const ScratchTree &tree) {
  const Rig rig(tree);
  CHECK(rig.Folders().has_value());
  const fs::path file = rig.root / "org.example/1/settings.kdl";
  Put(file, "hello");
  for (const mode_t mode : {mode_t{0000}, mode_t{0777}, mode_t{0600}}) {
    Chmod(file, mode);
    const auto prepared = rig.File();
    CHECK(Holds<Stamp>(prepared));
    CHECK(Mode(file) == 0644);
  }
  CHECK(rig.log.lines.empty());
}

// The config file, in its folders, that another uid owns.
fs::path ForeignOwnedFile(const Rig &rig) {
  CHECK(rig.Folders().has_value());
  const fs::path file = rig.root / "org.example/1/settings.kdl";
  Put(file, "hello");
  Chown(file, kForeign, kForeign);
  return file;
}

void TestAFileAnotherUidOwnsIsReplacedByACopyAndMovedAside(
    const ScratchTree &tree) {
  const Rig rig(tree);
  const fs::path file = ForeignOwnedFile(rig);
  const auto prepared = rig.File();
  CHECK(Holds<Stamp>(prepared));
  CHECK(Slurp(file) == "hello");
  CHECK(Stat(file).st_uid == ::geteuid());
  CHECK(Mode(file) == 0644);
  const auto old = Starting(rig.root / "org.example/1", "settings.kdl.broken-");
  CHECK(old.size() == 1);
  CHECK(Stat(rig.root / "org.example/1" / First(old)).st_uid == kForeign);
  CHECK(rig.log.Count("settings.kdl: owned by 4242:4242; moved to") == 1);
}

void TestAnythingButARegularFileIsMovedAsideNotFollowed(
    const ScratchTree &tree) {
  const Rig rig(tree);
  CHECK(rig.Folders().has_value());
  const fs::path file = rig.root / "org.example/1/settings.kdl";
  Put(rig.root / "target", "t");
  for (int kind = 0; kind < 3; ++kind) {
    fs::remove_all(file);
    if (kind == 0) {
      fs::create_directory(file);
    } else if (kind == 1) {
      fs::create_symlink("../../target", file);
    } else {
      ::mkfifo(file.c_str(), 0600);
    }
    const auto prepared = rig.File();
    CHECK(Holds<MovedAside>(prepared));
    CHECK(!Exists(file));
  }
  CHECK(Slurp(rig.root / "target") == "t");
  CHECK(rig.log.Count("settings.kdl: not a file; moved to") == 3);
}

void TestALeftoverStagingFileOfAnyKindIsRemoved(const ScratchTree &tree) {
  const Rig rig(tree);
  CHECK(rig.Folders().has_value());
  const fs::path staging = rig.root / "org.example/1/settings.kdl.new";
  Put(staging / "inside/deep", "x");
  CHECK(rig.File().has_value());
  CHECK(!Exists(staging));
  Put(staging, "leftover");
  CHECK(rig.File().has_value());
  CHECK(!Exists(staging));
}

void TestAStagingFileStillTakenFailsTheWalkAndKeepsTheOldFile(
    const ScratchTree &tree) {
  const Rig rig(tree);
  const fs::path file = ForeignOwnedFile(rig);
  fs::path deep = rig.root / "org.example/1/settings.kdl.new";
  for (int level = 0; level < solibre::config::kRemoveDepth + 2; ++level) {
    deep /= "d";
  }
  Put(deep / "leaf", "x");
  CHECK(FailedWith(rig.File(), EEXIST));
  CHECK(Stat(file).st_uid == kForeign);
  CHECK(Slurp(file) == "hello");
}

// A read of one chunk past a whole number of chunks still sees the byte over.
void TestReadAtMostSeesTheByteOverAtAChunkBoundary(const ScratchTree &tree) {
  constexpr std::size_t kChunk = std::size_t{16} * 1024;
  const fs::path root = tree.Root();
  Put(root / "over", std::string(kChunk + 1, 'x'));
  Put(root / "exact", std::string(kChunk, 'x'));
  const UniqueFd top = OpenDir(root);
  const auto read = [&top](const char *name) {
    const auto file = OpenRegular(top.Get(), name);
    return file.has_value()
               ? ReadAtMost(file->fd.Get(), kChunk).value_or("?").size()
               : std::size_t{0};
  };
  CHECK(read("over") == kChunk + 1);
  CHECK(read("exact") == kChunk);
}

// The folder's duplicate may be descriptor 0, which is a descriptor like any.
void TestAFolderIsListedWhenTheLowestFreeDescriptorIsZero(
    const ScratchTree &tree) {
  const fs::path root = tree.Root();
  Put(root / "d/a", "x");
  Put(root / "d/b", "x");
  const UniqueFd folder = OpenDir(root / "d");
  const int saved = ::dup(STDIN_FILENO);
  ::close(STDIN_FILENO);
  std::set<std::string> seen;
  ForEachEntry(folder.Get(), [&seen](const std::string &name) {
    seen.insert(name);
    return true;
  });
  if (saved >= 0) {
    ::dup2(saved, STDIN_FILENO);
    ::close(saved);
  }
  CHECK(seen == (std::set<std::string>{"a", "b"}));
}

// A walk for an owner nobody has: each copy it makes is the process's own, so
// the entry is never as it should be.
Tree WalkOfAnotherOwner(const Layout &layout, FakeLog &log) {
  return Tree(
      layout, Owner{.uid = kForeign, .gid = kForeign},
      [](std::string_view) { return false; }, log);
}

void TestAFolderThatIsNeverRightIsRepairedThreeTimesThenFails(
    const ScratchTree &tree) {
  Rig rig(tree);
  Put(rig.root / "org.example/1/settings.kdl", "mine");
  const Tree walk = WalkOfAnotherOwner(rig.layout, rig.log);
  const UniqueFd top = OpenDir(rig.root);
  CHECK(FailedWith(walk.EnsureFolders(top.Get(), Config()), EIO));
  CHECK(rig.log.Count("org.example: owned by") ==
        solibre::config::kRepairRounds);
}

void TestAFileThatIsNeverRightIsRepairedThreeTimesThenFails(
    const ScratchTree &tree) {
  Rig rig(tree);
  CHECK(rig.Folders().has_value());
  Put(rig.root / "org.example/1/settings.kdl", "mine");
  const Tree walk = WalkOfAnotherOwner(rig.layout, rig.log);
  const UniqueFd version = OpenDir(rig.root / "org.example/1");
  CHECK(FailedWith(walk.EnsureFile(version.Get(), Config()), EIO));
  CHECK(rig.log.Count("settings.kdl: owned by") ==
        solibre::config::kRepairRounds);
}

// A folder that can't be made says why, as the errno of the refused make.
void TestAFolderThatCantBeMadeFailsWithTheErrnoOfTheMake(
    const ScratchTree &tree) {
  const Rig rig(tree);
  const UniqueFd top = OpenDir(rig.root);
  const int status = RunInChild([&rig, &top] {
    if (::setgid(kForeign) != 0 || ::setuid(kForeign) != 0) {
      return 2;
    }
    const auto made = rig.walk.EnsureFolders(top.Get(), Config());
    return !made.has_value() && made.error().error == EACCES ? 0 : 1;
  });
  CHECK(status == 0);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  RunTreeCases(argc, argv,
               {TestToStampGivesWhatFstatFound,
                TestTheProcessOwnerIsTheEffectiveUserAndGroup,
                TestAFolderOpensButALinkOrAFileDoesNot,
                TestARegularFileOpensAndAnythingElseIsUnreadable,
                TestAFileSwappedAfterTheWalkIsUnreadable,
                TestReadAtMostStopsOneByteOverTheLimit,
                TestAModeIsGivenToAFileTheCallerCannotOpen,
                TestEntriesAreVisitedOneAtATimeUntilVisitStops,
                TestAMovedAsideEntryHasTheNameAndTheContent,
                TestAMovedAsideEntryKeepsTheNewestThreeCopies,
                TestMovingAMissingEntryAsideFails,
                TestMissingFoldersAreMadeWith0755,
                TestAFolderWithTheWrongModeIsFixedSilently,
                TestAFileWhereAFolderShouldBeIsMovedAsideAndLogged,
                TestALinkWhereAFolderShouldBeIsMovedAsideNotFollowed,
                TestAFolderAnotherUidOwnsIsReplacedByACopy,
                TestTheReplacedFolderIsMovedAsideWholeAndLogged,
                TestAReservedAppFolderAnotherUidOwnsIsLeftAsItIs,
                TestALeftoverStagingFolderOfAnyKindIsRemovedAndANeighbourIsNot,
                TestAStagingNameStillTakenFailsTheWalkAndKeepsTheOldFolder,
                TestAMissingFileIsMissing,
                TestAFileAsItShouldBeGivesItsStamp,
                TestAFileWithTheWrongModeIsFixedEvenAtMode0000,
                TestAFileAnotherUidOwnsIsReplacedByACopyAndMovedAside,
                TestAnythingButARegularFileIsMovedAsideNotFollowed,
                TestALeftoverStagingFileOfAnyKindIsRemoved,
                TestAStagingFileStillTakenFailsTheWalkAndKeepsTheOldFile,
                TestReadAtMostSeesTheByteOverAtAChunkBoundary,
                TestAFolderIsListedWhenTheLowestFreeDescriptorIsZero,
                TestAFolderThatIsNeverRightIsRepairedThreeTimesThenFails,
                TestAFileThatIsNeverRightIsRepairedThreeTimesThenFails,
                TestAFolderThatCantBeMadeFailsWithTheErrnoOfTheMake});
  return check_status();
}
