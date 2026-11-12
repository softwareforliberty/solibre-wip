// A fake sysfs tree in the test's scratch folder, and a way to run a check
// as the non-root identity (R25), for the tests of the layers that read files.
#ifndef SOLIBRE_UDEV_TESTS_FAKE_TREE_H_
#define SOLIBRE_UDEV_TESTS_FAKE_TREE_H_

#include <sys/wait.h>
#include <unistd.h>

#include <grp.h>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <span>
#include <string>
#include <system_error>

namespace solibre::udev {

/// An identity with no rights to the scratch tree's files, for R25.
inline constexpr unsigned kNobody = 65534;

/// A fake tree under the scratch folder, removed when it goes out of scope.
class Tree {
 public:
  explicit Tree(const std::string &scratch)
      : root_(std::filesystem::path(scratch) /
              ("sysfs-" + std::to_string(::getpid()))) {
    namespace fs = std::filesystem;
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
    std::filesystem::remove_all(root_, error);
  }
  Tree(const Tree &) = delete;
  Tree &operator=(const Tree &) = delete;
  Tree(Tree &&) = delete;
  Tree &operator=(Tree &&) = delete;

  [[nodiscard]] std::string Root() const { return root_.string(); }

  /// Writes a file with its folders.
  void File(const std::string &relative, const std::string &content) const {
    std::error_code error;
    std::filesystem::create_directories((root_ / relative).parent_path(),
                                        error);
    std::ofstream(root_ / relative) << content;
  }
  /// Makes a folder.
  void Dir(const std::string &relative) const {
    std::error_code error;
    std::filesystem::create_directories(root_ / relative, error);
  }
  /// Makes a symbolic link with its folders, in place of any entry there.
  void Link(const std::string &relative, const std::string &target) const {
    std::error_code error;
    std::filesystem::create_directories((root_ / relative).parent_path(),
                                        error);
    std::filesystem::remove(root_ / relative, error);
    std::filesystem::create_symlink(target, root_ / relative, error);
  }
  /// Leaves a file with no permission for anyone, so that its owner, when not
  /// root, is refused it too: a test run as the non-root identity and one run
  /// as root, which drops to nobody, are both refused it (R25).
  void MakeUnreadable(const std::string &relative) const {
    std::error_code error;
    std::filesystem::permissions(root_ / relative, std::filesystem::perms::none,
                                 std::filesystem::perm_options::replace, error);
  }

 private:
  std::filesystem::path root_;
};

/// A device in the tree: a folder with a uevent file and a subsystem link.
inline void AddDevice(const Tree &tree, const std::string &relative,
                      const std::string &subsystem) {
  tree.File(relative + "/uevent", "x=1\n");
  tree.Link(relative + "/subsystem", "../../../class/" + subsystem);
}

/// A case that works on a fresh tree.
using TreeCase = void (*)(const Tree &);

/// Runs each case on a tree of its own under the scratch folder, which is the
/// program's first argument or else the system's temporary folder.
inline void RunTreeCases(int argc, char **argv,
                         std::initializer_list<TreeCase> cases) {
  const std::span<char *> arguments(argv, static_cast<std::size_t>(argc));
  const std::string scratch =
      arguments.size() > 1 ? arguments[1]
                           : std::filesystem::temp_directory_path().string();
  std::error_code error;
  std::filesystem::create_directories(scratch, error);
  for (const TreeCase test_case : cases) {
    const Tree tree(scratch);
    test_case(tree);
  }
}

/// Runs `body` as the unprivileged identity in a child, and tells whether it
/// returned true. A process that is not root runs as itself.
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

}  // namespace solibre::udev

#endif  // SOLIBRE_UDEV_TESTS_FAKE_TREE_H_
