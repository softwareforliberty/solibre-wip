#include "service/sys/watcher.h"

#include <sys/inotify.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <memory>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "kit/unique_fd.h"
#include "service/core/layout.h"
#include "service/core/ports.h"

namespace solibre::config {

namespace {

// Everything that can change a config file, or a folder on its way.
constexpr std::uint32_t kMask = IN_CREATE | IN_DELETE | IN_MOVED_FROM |
                                IN_MOVED_TO | IN_MODIFY | IN_CLOSE_WRITE |
                                IN_ATTRIB | IN_DELETE_SELF | IN_MOVE_SELF |
                                IN_ONLYDIR | IN_DONT_FOLLOW;
// A folder that is moved or deleted ends its descriptor.
constexpr std::uint32_t kEndsFolder =
    IN_MOVE_SELF | IN_DELETE_SELF | IN_IGNORED;
constexpr std::size_t kBuffer = std::size_t{4} * 1024;

}  // namespace

std::expected<std::unique_ptr<Watcher>, int> Watcher::Create(
    const Layout &layout) {
  kit::UniqueFd fd(::inotify_init1(IN_NONBLOCK | IN_CLOEXEC));
  if (!fd.Valid()) {
    return std::unexpected(errno);
  }
  return std::unique_ptr<Watcher>(new Watcher(std::move(fd), layout));
}

void Watcher::Detach(const std::string &path) {
  const auto found = wd_of_.find(path);
  if (found == wd_of_.end()) {
    return;
  }
  const int wd = found->second;
  wd_of_.erase(found);
  std::set<std::string> &paths = paths_of_[wd];
  paths.erase(path);
  if (paths.empty()) {
    paths_of_.erase(wd);
    ::inotify_rm_watch(fd_.Get(), wd);
  }
}

void Watcher::Drop(int wd) {
  const auto found = paths_of_.find(wd);
  if (found == paths_of_.end()) {
    return;
  }
  for (const std::string &path : found->second) {
    wd_of_.erase(path);
  }
  paths_of_.erase(found);
  // The kernel may have dropped it already, which gives an error to ignore.
  ::inotify_rm_watch(fd_.Get(), wd);
}

void Watcher::Add(const std::string &path, const Subscription &subscription) {
  std::vector<Subscription> &subscribers = subscribers_[path];
  if (std::ranges::find(subscribers, subscription) == subscribers.end()) {
    subscribers.push_back(subscription);
    paths_of_address_[subscription.address].push_back(path);
  }
  // Asks the kernel every time: the folder at `path` may be another folder
  // than the one watched before, and then the descriptor is another too.
  const int wd = ::inotify_add_watch(fd_.Get(), path.c_str(), kMask);
  if (wd < 0) {
    Detach(path);
    return;
  }
  const auto known = wd_of_.find(path);
  if (known != wd_of_.end() && known->second == wd) {
    return;
  }
  Detach(path);
  wd_of_[path] = wd;
  paths_of_[wd].insert(path);
}

void Watcher::Watch(const Address &address) {
  const std::string root = layout_.Root(address.scope);
  const std::string app = layout_.AppPath(address);
  Add(root, Subscription{.address = address, .next = address.app});
  Add(app, Subscription{.address = address,
                        .next = Layout::VersionFolder(address.version)});
  Add(layout_.VersionPath(address),
      Subscription{.address = address, .next = Layout::FileName(address.name)});
}

void Watcher::Unwatch(const Address &address) {
  const auto owned = paths_of_address_.find(address);
  if (owned == paths_of_address_.end()) {
    return;
  }
  for (const std::string &path : owned->second) {
    std::vector<Subscription> &subscribers = subscribers_[path];
    std::erase_if(subscribers, [&address](const Subscription &subscription) {
      return subscription.address == address;
    });
    if (subscribers.empty()) {
      subscribers_.erase(path);
      Detach(path);
    }
  }
  paths_of_address_.erase(owned);
}

void Watcher::Touch(int wd, const std::string &name, bool ends,
                    std::set<Address> &touched) const {
  const auto paths = paths_of_.find(wd);
  if (paths == paths_of_.end()) {
    return;
  }
  for (const std::string &path : paths->second) {
    const auto subscribers = subscribers_.find(path);
    if (subscribers == subscribers_.end()) {
      continue;
    }
    for (const Subscription &subscription : subscribers->second) {
      // The folder's own move or delete concerns everyone under it.
      if (ends || name.empty() || name == subscription.next) {
        touched.insert(subscription.address);
      }
    }
  }
}

std::vector<Address> Watcher::Drain() {
  std::set<Address> touched;
  alignas(inotify_event) std::array<char, kBuffer> buffer{};
  while (true) {
    const ssize_t got = ::read(fd_.Get(), buffer.data(), buffer.size());
    if (got <= 0) {
      break;
    }
    std::span<const char> events(buffer.data(), static_cast<std::size_t>(got));
    while (events.size() >= sizeof(inotify_event)) {
      inotify_event event{};
      std::memcpy(&event, events.data(), sizeof event);
      // The name is NUL-padded to `len` bytes.
      const std::span<const char> padded = events.subspan(
          sizeof event,
          std::min<std::size_t>(event.len, events.size() - sizeof event));
      const std::string name(padded.begin(), std::ranges::find(padded, '\0'));
      events = events.subspan(sizeof event + padded.size());
      if ((event.mask & IN_Q_OVERFLOW) != 0) {
        // Events were lost: every watched address may have changed.
        for (const auto &[address, paths] : paths_of_address_) {
          touched.insert(address);
        }
        continue;
      }
      const bool ends = (event.mask & kEndsFolder) != 0;
      Touch(event.wd, name, ends, touched);
      if (ends) {
        Drop(event.wd);
      }
    }
  }
  return {touched.begin(), touched.end()};
}

}  // namespace solibre::config
