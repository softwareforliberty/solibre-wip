// A scratch tree for the helper's system tests: files, folders, links and
// devices under the test's scratch folder, removed when it goes out of scope.
#ifndef SOLIBRE_DISPLAY_TESTS_SCRATCH_TREE_H_
#define SOLIBRE_DISPLAY_TESTS_SCRATCH_TREE_H_

#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <span>
#include <string>
#include <system_error>

namespace solibre::display {

// The mode of the nodes the tests make: their owner's alone.
inline constexpr mode_t kOwnerOnly = 0600;

class ScratchTree {
 public:
  explicit ScratchTree(const std::string &scratch)
      : root_(std::filesystem::path(scratch) /
              ("seat-" + std::to_string(::getpid()))) {
    std::error_code error;
    std::filesystem::remove_all(root_, error);
    std::filesystem::create_directories(root_, error);
  }
  ~ScratchTree() {
    std::error_code error;
    std::filesystem::remove_all(root_, error);
  }
  ScratchTree(const ScratchTree &) = delete;
  ScratchTree &operator=(const ScratchTree &) = delete;
  ScratchTree(ScratchTree &&) = delete;
  ScratchTree &operator=(ScratchTree &&) = delete;

  [[nodiscard]] std::string Root() const { return root_.string(); }

  void File(const std::string &relative) const {
    std::error_code error;
    std::filesystem::create_directories((root_ / relative).parent_path(),
                                        error);
    std::ofstream(root_ / relative) << "x";
  }

  void Dir(const std::string &relative) const {
    std::error_code error;
    std::filesystem::create_directories(root_ / relative, error);
  }

  void Link(const std::string &relative, const std::string &target) const {
    std::error_code error;
    std::filesystem::create_directories((root_ / relative).parent_path(),
                                        error);
    std::filesystem::remove(root_ / relative, error);
    std::filesystem::create_symlink(target, root_ / relative, error);
  }

  void Fifo(const std::string &relative) const {
    std::error_code error;
    std::filesystem::create_directories((root_ / relative).parent_path(),
                                        error);
    ::mkfifo((root_ / relative).c_str(), kOwnerOnly);
  }

  /// Gives the entry exactly this mode.
  void SetMode(const std::string &relative, std::filesystem::perms mode) const {
    std::error_code error;
    std::filesystem::permissions(root_ / relative, mode,
                                 std::filesystem::perm_options::replace, error);
  }

  /// Makes a character device node; false when this process may not.
  [[nodiscard]] bool CharDevice(const std::string &relative, unsigned major_id,
                                unsigned minor_id) const {
    std::error_code error;
    std::filesystem::create_directories((root_ / relative).parent_path(),
                                        error);
    return ::mknod((root_ / relative).c_str(), S_IFCHR | kOwnerOnly,
                   makedev(major_id, minor_id)) == 0;
  }

 private:
  std::filesystem::path root_;
};

using TreeCase = void (*)(const ScratchTree &);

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
    const ScratchTree tree(scratch);
    test_case(tree);
  }
}

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_TESTS_SCRATCH_TREE_H_
