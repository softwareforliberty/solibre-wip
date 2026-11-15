// A scratch tree for the helper's system tests: files, folders, links and
// devices under the test's scratch folder, removed when it goes out of scope.
#ifndef SOLIBRE_TESTS_SUPPORT_SCRATCH_TREE_H_
#define SOLIBRE_TESTS_SUPPORT_SCRATCH_TREE_H_

#include <fcntl.h>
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

#include "kit/unique_fd.h"

namespace solibre::testing {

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

  /// The folder at `relative`, opened for reading; invalid when it is not one.
  [[nodiscard]] kit::UniqueFd OpenFolder(const std::string &relative) const {
    const std::string path = root_.string() + "/" + relative;
    // open is variadic in its C declaration.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
    return kit::UniqueFd(::open(path.c_str(), O_RDONLY | O_DIRECTORY));
  }

  void File(const std::string &relative) const {
    MakeParents(relative);
    std::ofstream(root_ / relative) << "x";
  }

  void Dir(const std::string &relative) const {
    std::error_code error;
    std::filesystem::create_directories(root_ / relative, error);
  }

  void Link(const std::string &relative, const std::string &target) const {
    MakeParents(relative);
    std::error_code error;
    std::filesystem::remove(root_ / relative, error);
    std::filesystem::create_symlink(target, root_ / relative, error);
  }

  void Fifo(const std::string &relative) const {
    MakeParents(relative);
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
    MakeParents(relative);
    return ::mknod((root_ / relative).c_str(), S_IFCHR | kOwnerOnly,
                   makedev(major_id, minor_id)) == 0;
  }

 private:
  // Makes the folders above an entry.
  void MakeParents(const std::string &relative) const {
    std::error_code error;
    std::filesystem::create_directories((root_ / relative).parent_path(),
                                        error);
  }

  std::filesystem::path root_;
};

using TreeCase = void (*)(const ScratchTree &);

/// The scratch folder, which is the program's first argument or else the
/// system's temporary folder, made if it is missing.
inline std::string ScratchFolder(int argc, char **argv) {
  const std::span<char *> arguments(argv, static_cast<std::size_t>(argc));
  std::string folder = arguments.size() > 1
                           ? std::string(arguments[1])
                           : std::filesystem::temp_directory_path().string();
  std::error_code error;
  std::filesystem::create_directories(folder, error);
  return folder;
}

/// Runs each case on a tree of its own under the scratch folder.
inline void RunTreeCases(int argc, char **argv,
                         std::initializer_list<TreeCase> cases) {
  const std::string scratch = ScratchFolder(argc, argv);
  for (const TreeCase test_case : cases) {
    const ScratchTree tree(scratch);
    test_case(tree);
  }
}

}  // namespace solibre::testing

#endif  // SOLIBRE_TESTS_SUPPORT_SCRATCH_TREE_H_
