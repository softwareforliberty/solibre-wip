// R30's watches: one inotify descriptor over the scope root, the app folder and
// the version folder of each watched config.
#ifndef SOLIBRE_CONFIG_SERVICE_SYS_WATCHER_H_
#define SOLIBRE_CONFIG_SERVICE_SYS_WATCHER_H_

#include <cstddef>
#include <expected>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "kit/unique_fd.h"
#include "service/core/layout.h"
#include "service/core/ports.h"

namespace solibre::config {

class Watcher : public Watches {
 public:
  /// Makes the inotify descriptor, which `layout` names the roots of. The
  /// errno on a failure.
  static std::expected<std::unique_ptr<Watcher>, int> Create(
      const Layout &layout);

  /// Watches the three folders of `address`, by absolute path with
  /// `IN_ONLYDIR` and `IN_DONT_FOLLOW`. It asks the kernel for each folder
  /// every time, so a folder that is new, or is another folder than before,
  /// is watched too.
  void Watch(const Address &address) override;
  /// Stops watching `address`, and every descriptor only it needed.
  void Unwatch(const Address &address) override;

  /// The descriptor to watch for readability.
  [[nodiscard]] int Fd() const { return fd_.Get(); }

  /// Reads the events waiting, and gives the addresses they touch: one
  /// naming the file or the next folder on the way to it, one that ends a
  /// folder on the way, and every watched address after a lost event.
  [[nodiscard]] std::vector<Address> Drain();

  /// The watch descriptors held, for the tests.
  [[nodiscard]] std::size_t DescriptorCount() const { return paths_of_.size(); }

 private:
  // Plain values: their members are their interface.
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)

  /// Who wants an event under a watched path.
  struct Subscription {
    Address address;
    /// The next path component an event must name, or empty for any.
    std::string next;

    bool operator==(const Subscription &) const = default;
  };

  // NOLINTEND(misc-non-private-member-variables-in-classes)

  Watcher(kit::UniqueFd fd, const Layout &layout)
      : fd_(std::move(fd)), layout_(layout) {}

  void Add(const std::string &path, const Subscription &subscription);
  /// Takes `path` off the descriptor it is on, removing the descriptor once no
  /// path names it.
  void Detach(const std::string &path);
  /// Drops a descriptor and every path that names it. The subscriptions stay,
  /// for the next `Watch`.
  void Drop(int wd);
  /// Notes who an event on `wd` naming `name` concerns.
  void Touch(int wd, const std::string &name, bool ends,
             std::set<Address> &touched) const;

  kit::UniqueFd fd_;
  // The layout outlives the watcher, which `main.cc` makes from it.
  // NOLINTNEXTLINE(cppcoreguidelines-avoid-const-or-ref-data-members)
  const Layout &layout_;
  /// The paths each address is subscribed under, for `Unwatch`.
  std::map<Address, std::vector<std::string>> paths_of_address_;
  /// Who wants an event under each watched path.
  std::map<std::string, std::vector<Subscription>> subscribers_;
  /// The descriptor each path is on, and every path each descriptor names:
  /// the kernel gives one descriptor to one inode, so a folder with two paths
  /// has two.
  std::map<std::string, int> wd_of_;
  std::map<int, std::set<std::string>> paths_of_;
};

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_SERVICE_SYS_WATCHER_H_
