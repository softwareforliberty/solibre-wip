// Covers: gui-toolchain R18, R25, R26
//
// The sysfs tree read through one root descriptor, over fake trees in the
// test's scratch folder, and the descriptor holder beside it.
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <grp.h>
#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "../../support/check.h"
#include "core/syspath.h"
#include "sys/sysfs.h"
#include "sys/unique_fd.h"

namespace {

namespace fs = std::filesystem;

using solibre::udev::DirEntry;
using solibre::udev::ResolveSyspath;
using solibre::udev::Sysfs;
using solibre::udev::UniqueFd;

// An identity with no rights to the scratch tree's files, for R25.
constexpr unsigned kNobody = 65534;

// The longest attribute read: 64 KiB.
constexpr std::size_t kMaxAttribute = std::size_t{1} << 16U;

// Bytes past the limit that a file holds.
constexpr std::size_t kPastTheLimit = 5000;

// A fake tree under the scratch folder, removed when it goes out of scope.
class Tree {
 public:
  explicit Tree(const std::string &scratch)
      : root_(fs::path(scratch) / ("sysfs-" + std::to_string(::getpid()))) {
    std::error_code error;
    fs::remove_all(root_, error);
    fs::create_directories(root_, error);
    // Another identity must reach the tree, to be refused its files (R25).
    fs::permissions(fs::path(scratch), fs::perms::others_exec,
                    fs::perm_options::add, error);
    fs::permissions(root_, fs::perms::others_exec | fs::perms::others_read,
                    fs::perm_options::add, error);
  }
  ~Tree() {
    std::error_code error;
    fs::remove_all(root_, error);
  }
  Tree(const Tree &) = delete;
  Tree &operator=(const Tree &) = delete;
  Tree(Tree &&) = delete;
  Tree &operator=(Tree &&) = delete;

  [[nodiscard]] std::string Root() const { return root_.string(); }

  void File(const std::string &relative, const std::string &content) const {
    std::error_code error;
    fs::create_directories((root_ / relative).parent_path(), error);
    std::ofstream(root_ / relative) << content;
  }
  void Dir(const std::string &relative) const {
    std::error_code error;
    fs::create_directories(root_ / relative, error);
  }
  void Link(const std::string &relative, const std::string &target) const {
    std::error_code error;
    fs::create_directories((root_ / relative).parent_path(), error);
    fs::create_symlink(target, root_ / relative, error);
  }

 private:
  fs::path root_;
};

// The names of the entries, sorted, with a trailing / on each folder.
std::vector<std::string> Names(const std::vector<DirEntry> &entries) {
  std::vector<std::string> names;
  names.reserve(entries.size());
  for (const DirEntry &entry : entries) {
    names.push_back(entry.name + (entry.is_directory ? "/" : ""));
  }
  std::ranges::sort(names);
  return names;
}

// Opens the tree, which the case made.
Sysfs OpenTree(const Tree &tree) {
  auto sysfs = Sysfs::Open(tree.Root());
  CHECK(sysfs.has_value());
  return std::move(*sysfs);
}

void TestOpenKeepsTheRootPath() {
  const auto sysfs = Sysfs::Open("/");
  CHECK(sysfs.has_value());
  if (sysfs.has_value()) {
    CHECK(sysfs->Root() == "/");
  }
}

void TestOpenFailsForAMissingRootOrAFile(const Tree &tree) {
  tree.File("plain", "x");
  const auto missing = Sysfs::Open(tree.Root() + "/none");
  CHECK(!missing.has_value());
  CHECK(missing.error() == ENOENT);
  const auto file = Sysfs::Open(tree.Root() + "/plain");
  CHECK(!file.has_value());
  CHECK(file.error() == ENOTDIR);
}

void TestAnAttributeIsRead(const Tree &tree) {
  tree.File("devices/a/uevent", "MAJOR=13\nMINOR=64\n");
  tree.File("devices/a/empty", "");
  const Sysfs sysfs = OpenTree(tree);
  const auto content = sysfs.ReadAttribute("devices/a/uevent");
  CHECK(content.has_value());
  if (content.has_value()) {
    CHECK(*content == "MAJOR=13\nMINOR=64\n");
  }
  const auto empty = sysfs.ReadAttribute("devices/a/empty");
  CHECK(empty.has_value());
  if (empty.has_value()) {
    CHECK(empty->empty());
  }
}

void TestAnAttributeIsReadUpToSixtyFourKibibytes(const Tree &tree) {
  tree.File("big", std::string(kMaxAttribute + kPastTheLimit, 'x'));
  tree.File("exact", std::string(kMaxAttribute, 'y'));
  const Sysfs sysfs = OpenTree(tree);
  const auto big = sysfs.ReadAttribute("big");
  CHECK(big.has_value());
  if (big.has_value()) {
    CHECK(big->size() == kMaxAttribute);
  }
  const auto exact = sysfs.ReadAttribute("exact");
  CHECK(exact.has_value());
  if (exact.has_value()) {
    CHECK(exact->size() == kMaxAttribute);
  }
}

void TestAMissingAttributeIsAnError(const Tree &tree) {
  tree.Dir("devices");
  const Sysfs sysfs = OpenTree(tree);
  CHECK(sysfs.ReadAttribute("devices/none").error() == ENOENT);
  CHECK(sysfs.ReadAttribute("none/none").error() == ENOENT);
}

void TestAFolderOrAFifoIsNotAnAttribute(const Tree &tree) {
  tree.Dir("devices");
  const std::string fifo = tree.Root() + "/pipe";
  CHECK(::mkfifo(fifo.c_str(), 0600) == 0);
  const Sysfs sysfs = OpenTree(tree);
  CHECK(sysfs.ReadAttribute("devices").error() == EISDIR);
  CHECK(sysfs.ReadAttribute("pipe").error() == EINVAL);
}

void TestAbsoluteAndDotDotAttributePathsAreRefused(const Tree &tree) {
  tree.File("a/file", "inside");
  const Sysfs sysfs = OpenTree(tree);
  CHECK(sysfs.ReadAttribute("/etc/passwd").error() == EINVAL);
  CHECK(sysfs.ReadAttribute(tree.Root() + "/a/file").error() == EINVAL);
  CHECK(sysfs.ReadAttribute("../x").error() == EINVAL);
  CHECK(sysfs.ReadAttribute("a/../a/file").error() == EINVAL);
}

void TestAbsoluteAndDotDotLinkAndFolderPathsAreRefused(const Tree &tree) {
  tree.Dir("a");
  const Sysfs sysfs = OpenTree(tree);
  CHECK(sysfs.ReadLink("/etc").error() == EINVAL);
  CHECK(sysfs.ReadLink("a/..").error() == EINVAL);
  CHECK(sysfs.ListDirectory("/etc").error() == EINVAL);
  CHECK(sysfs.ListDirectory("a/../..").error() == EINVAL);
}

void TestAbsoluteAndDotDotPathsDoNotExist(const Tree &tree) {
  tree.File("a/file", "inside");
  const Sysfs sysfs = OpenTree(tree);
  CHECK(!sysfs.Exists("/etc"));
  CHECK(!sysfs.Exists("a/../a/file"));
}

void TestARelativeEmptyPathIsNotAnAttribute(const Tree &tree) {
  tree.Dir("a");
  const Sysfs sysfs = OpenTree(tree);
  CHECK(sysfs.ReadAttribute("").error() == EINVAL);
  CHECK(sysfs.ReadAttribute("/").error() == EINVAL);
}

void TestASymlinkedFileIsNotFollowed(const Tree &tree) {
  tree.File("real", "secret");
  tree.Link("link", "real");
  const Sysfs sysfs = OpenTree(tree);
  const auto content = sysfs.ReadAttribute("link");
  CHECK(!content.has_value());
  CHECK(content.error() == ELOOP);
}

void TestASymlinkedFolderIsNotWalkedThrough(const Tree &tree) {
  tree.File("real/file", "secret");
  tree.Link("folder", "real");
  tree.Link("up", "..");
  const Sysfs sysfs = OpenTree(tree);
  const auto through = sysfs.ReadAttribute("folder/file");
  CHECK(!through.has_value());
  const int refusal = through.error();
  const bool refused = refusal == ELOOP || refusal == ENOTDIR;
  CHECK(refused);
  CHECK(!sysfs.ReadAttribute("up/real/file").has_value());
  CHECK(!sysfs.ListDirectory("folder").has_value());
  CHECK(!sysfs.ReadLink("folder/file").has_value());
}

// What reading the link at `relative` gives: its target, "none" for an entry
// that is not a link, or "errno N".
std::string LinkOf(const Sysfs &sysfs, std::string_view relative) {
  const auto link = sysfs.ReadLink(relative);
  if (!link.has_value()) {
    return "errno " + std::to_string(link.error());
  }
  return link->value_or("none");
}

void TestALinkIsRead(const Tree &tree) {
  tree.File("real", "x");
  tree.Link("devices/a/subsystem", "../../class/input");
  tree.Link("loop", "loop");
  const Sysfs sysfs = OpenTree(tree);
  CHECK(LinkOf(sysfs, "devices/a/subsystem") == "../../class/input");
  CHECK(LinkOf(sysfs, "loop") == "loop");
}

void TestAnEntryThatIsNotALinkReadsAsNone(const Tree &tree) {
  tree.File("real", "x");
  tree.Dir("folder");
  const Sysfs sysfs = OpenTree(tree);
  CHECK(LinkOf(sysfs, "real") == "none");
  CHECK(LinkOf(sysfs, "folder") == "none");
  CHECK(LinkOf(sysfs, "none") == "errno " + std::to_string(ENOENT));
}

void TestAFolderIsListed(const Tree &tree) {
  tree.File("devices/uevent", "x");
  tree.Dir("devices/a");
  tree.Link("devices/link", "a");
  tree.File("top", "x");
  const Sysfs sysfs = OpenTree(tree);
  const auto entries = sysfs.ListDirectory("devices");
  CHECK(entries.has_value());
  if (entries.has_value()) {
    const std::vector<std::string> expected = {"a/", "link", "uevent"};
    CHECK(Names(*entries) == expected);
  }
}

void TestTheRootIsListedByTheEmptyPath(const Tree &tree) {
  tree.Dir("devices");
  tree.File("version", "x");
  const Sysfs sysfs = OpenTree(tree);
  const auto entries = sysfs.ListDirectory("");
  CHECK(entries.has_value());
  if (entries.has_value()) {
    const std::vector<std::string> expected = {"devices/", "version"};
    CHECK(Names(*entries) == expected);
  }
}

void TestAnEmptyFolderListsNothing(const Tree &tree) {
  tree.Dir("empty");
  const Sysfs sysfs = OpenTree(tree);
  const auto entries = sysfs.ListDirectory("empty");
  CHECK(entries.has_value());
  if (entries.has_value()) {
    CHECK(entries->empty());
  }
}

void TestListingFailsForAMissingFolderOrAFile(const Tree &tree) {
  tree.File("plain", "x");
  const Sysfs sysfs = OpenTree(tree);
  CHECK(sysfs.ListDirectory("none").error() == ENOENT);
  CHECK(sysfs.ListDirectory("plain").error() == ENOTDIR);
}

void TestExistsSeesFilesFoldersAndLinks(const Tree &tree) {
  tree.File("a/file", "x");
  tree.Link("dangling", "nowhere");
  const Sysfs sysfs = OpenTree(tree);
  CHECK(sysfs.Exists("a"));
  CHECK(sysfs.Exists("a/file"));
  CHECK(sysfs.Exists("dangling"));
  CHECK(!sysfs.Exists("a/none"));
  CHECK(!sysfs.Exists("none/file"));
  CHECK(!sysfs.Exists(""));
}

void TestTheRootDescriptorSurvivesAMove(const Tree &tree) {
  tree.File("file", "x");
  Sysfs first = OpenTree(tree);
  const Sysfs second(std::move(first));
  CHECK(second.ReadAttribute("file").has_value());
  CHECK(second.Root() == tree.Root());
}

void TestSyspathResolvesOverARealTree(const Tree &tree) {
  tree.File("devices/a/uevent", "x");
  tree.Link("class/input/x", "../../devices/a");
  const Sysfs sysfs = OpenTree(tree);
  const auto resolved =
      ResolveSyspath(tree.Root() + "/class/input/x", tree.Root(), sysfs);
  CHECK(resolved.has_value());
  if (resolved.has_value()) {
    CHECK(*resolved == "devices/a");
  }
}

// Runs `body` as the unprivileged identity in a child, and tells whether it
// returned true. A process that is not root runs as itself.
template <typename Body>
bool AsNobody(Body body) {
  const pid_t child = ::fork();
  if (child == 0) {
    bool dropped = true;
    if (::geteuid() == 0) {
      dropped = ::setgroups(0, nullptr) == 0 && ::setgid(kNobody) == 0 &&
                ::setuid(kNobody) == 0;
    }
    ::_exit(dropped && body() ? 0 : 1);
  }
  int status = 0;
  return child > 0 && ::waitpid(child, &status, 0) == child &&
         WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

void TestAnUnreadableFileIsRefusedWithEacces(const Tree &tree) {
  tree.File("product_serial", "secret");
  tree.File("public", "open");
  const fs::path secret = fs::path(tree.Root()) / "product_serial";
  std::error_code error;
  fs::permissions(secret, fs::perms::owner_read | fs::perms::owner_write,
                  fs::perm_options::replace, error);
  fs::permissions(fs::path(tree.Root()) / "public", fs::perms::all,
                  fs::perm_options::replace, error);
  const std::string root = tree.Root();
  CHECK(AsNobody([&root] {
    const auto sysfs = Sysfs::Open(root);
    return sysfs.has_value() &&
           sysfs->ReadAttribute("product_serial").error() == EACCES &&
           sysfs->ReadAttribute("public").has_value();
  }));
}

void TestUniqueFdClosesWhatItOwns() {
  const int raw = ::dup(STDIN_FILENO);
  CHECK(raw >= 0);
  {
    const UniqueFd owned(raw);
    CHECK(owned.Valid());
    CHECK(owned.Get() == raw);
  }
  CHECK(::fcntl(raw, F_GETFD) == -1);
  CHECK(errno == EBADF);
}

void TestUniqueFdHoldsNoneByDefault() {
  const UniqueFd empty;
  CHECK(!empty.Valid());
  CHECK(empty.Get() == -1);
}

void TestUniqueFdMovesItsDescriptor() {
  UniqueFd first(::dup(STDIN_FILENO));
  const int raw = first.Get();
  UniqueFd second(std::move(first));
  // NOLINTNEXTLINE(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
  const bool first_emptied = !first.Valid();
  CHECK(first_emptied);
  CHECK(second.Get() == raw);
  UniqueFd third;
  third = std::move(second);
  CHECK(third.Get() == raw);
  // NOLINTNEXTLINE(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
  const bool second_emptied = !second.Valid();
  CHECK(second_emptied);
  CHECK(::fcntl(raw, F_GETFD) != -1);
}

void TestUniqueFdResetClosesTheOldDescriptor() {
  UniqueFd owned(::dup(STDIN_FILENO));
  const int raw = owned.Get();
  const int other = ::dup(STDIN_FILENO);
  owned.Reset(other);
  CHECK(::fcntl(raw, F_GETFD) == -1);
  CHECK(owned.Get() == other);
}

void TestUniqueFdReleaseGivesUpTheDescriptor() {
  UniqueFd owned(::dup(STDIN_FILENO));
  const int raw = owned.Release();
  CHECK(!owned.Valid());
  CHECK(::fcntl(raw, F_GETFD) != -1);
  ::close(raw);
}

}  // namespace

int main(int argc, char *argv[]) {
  const std::span<char *> arguments(argv, static_cast<std::size_t>(argc));
  const std::string scratch =
      arguments.size() > 1 ? arguments[1] : fs::temp_directory_path().string();
  std::error_code error;
  fs::create_directories(scratch, error);
  TestOpenKeepsTheRootPath();
  const std::vector<void (*)(const Tree &)> cases = {
      TestOpenFailsForAMissingRootOrAFile,
      TestAnAttributeIsRead,
      TestAnAttributeIsReadUpToSixtyFourKibibytes,
      TestAMissingAttributeIsAnError,
      TestAFolderOrAFifoIsNotAnAttribute,
      TestAbsoluteAndDotDotAttributePathsAreRefused,
      TestAbsoluteAndDotDotLinkAndFolderPathsAreRefused,
      TestAbsoluteAndDotDotPathsDoNotExist,
      TestARelativeEmptyPathIsNotAnAttribute,
      TestASymlinkedFileIsNotFollowed,
      TestASymlinkedFolderIsNotWalkedThrough,
      TestALinkIsRead,
      TestAnEntryThatIsNotALinkReadsAsNone,
      TestAFolderIsListed,
      TestTheRootIsListedByTheEmptyPath,
      TestAnEmptyFolderListsNothing,
      TestListingFailsForAMissingFolderOrAFile,
      TestExistsSeesFilesFoldersAndLinks,
      TestTheRootDescriptorSurvivesAMove,
      TestSyspathResolvesOverARealTree,
      TestAnUnreadableFileIsRefusedWithEacces,
  };
  for (const auto test_case : cases) {
    const Tree tree(scratch);
    test_case(tree);
  }
  TestUniqueFdClosesWhatItOwns();
  TestUniqueFdHoldsNoneByDefault();
  TestUniqueFdMovesItsDescriptor();
  TestUniqueFdResetClosesTheOldDescriptor();
  TestUniqueFdReleaseGivesUpTheDescriptor();
  return check_status();
}
