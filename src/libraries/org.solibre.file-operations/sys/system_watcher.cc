// The system watcher: inotify over one `O_PATH` descriptor for each watched
// file (file-tracking R1 to R7, research/inotify-o-path.md). A watch is on the
// file's inode, so a rename, or a folder above it renamed, leaves it watched,
// and its path is read from the descriptor's link in /proc.
#include <solibre/file-operations/watcher.h>

// jscpd:ignore-start (each file names the headers it uses, as the include
// check asks)
#include <fcntl.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <solibre/file-operations/ports.h>
#include "../core/watch_events.h"
#include "kit/unique_fd.h"
// jscpd:ignore-end

namespace solibre::fileoperations {

namespace {

// What the watch asks of the system for each file.
constexpr std::uint32_t kWatchMask =
    IN_MOVE_SELF | IN_ATTRIB | IN_MODIFY | IN_CLOSE_WRITE | IN_DELETE_SELF;

// The room one `read` of the descriptor gets: several events.
constexpr std::size_t kReadBytes = 4096;

// The longest path a link is read for.
constexpr std::size_t kPathBytes = 4096;

// Opens the file at `path` as itself, a link not followed, to hold it and
// name it to the system by its descriptor.
std::expected<kit::UniqueFd, int> OpenPath(const std::string &path) {
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  kit::UniqueFd file(::open(path.c_str(), O_PATH | O_NOFOLLOW | O_CLOEXEC));
  if (!file.Valid()) {
    return std::unexpected(errno);
  }
  return file;
}

// The link of the descriptor `fd` in /proc, which names the file it holds.
std::string ProcLink(int fd) { return "/proc/self/fd/" + std::to_string(fd); }

// Where the file held by `fd` is now, as the system names it.
std::optional<std::string> LinkTarget(int fd) {
  std::array<char, kPathBytes> buffer{};
  // The link is this process's own, of a descriptor it holds, and the path it
  // gives is checked before it is believed (R7).
  const ssize_t length = ::readlink(  // flawfinder: ignore
      ProcLink(fd).c_str(), buffer.data(), buffer.size());
  // A link as long as the buffer may have been cut, so it is not taken. The
  // system gives no path longer than PATH_MAX, which the buffer holds with its
  // NUL, so this is a guard no file meets.
  if (length <= 0 || static_cast<std::size_t>(length) >= buffer.size()) {
    return std::nullopt;
  }
  return std::string(buffer.data(), static_cast<std::size_t>(length));
}

// A file's modification time and size, which an overflow compares (R2).
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values.
struct Stamp {
  std::int64_t seconds = 0;
  std::int64_t nanoseconds = 0;
  std::int64_t size = 0;

  bool operator==(const Stamp &other) const = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

Stamp StampOf(const struct stat &info) {
  return {.seconds = info.st_mtim.tv_sec,
          .nanoseconds = info.st_mtim.tv_nsec,
          .size = info.st_size};
}

// One watched file.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain record the implementation reads and sets.
struct Held {
  kit::UniqueFd file;
  Identity identity;
  Stamp stamp;
  int wd = -1;
  std::string last_path;
  bool gone_reported = false;
  // Whether an `IN_MODIFY` came since the watch was made or last reported.
  bool modified = false;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

}  // namespace

class SysFileWatcher::Impl {
 public:
  explicit Impl(kit::UniqueFd inotify) : inotify_(std::move(inotify)) {}

  [[nodiscard]] int Descriptor() const { return inotify_.Get(); }

  std::expected<WatchStart, int> Watch(const std::string &path,
                                       Identity identity, WatchKey key) {
    End(key);
    auto held = Attach(path);
    if (!held) {
      return std::unexpected(held.error());
    }
    const bool same = held->identity == identity;
    by_wd_[held->wd].push_back(key);
    watches_.insert_or_assign(key, std::move(*held));
    return same ? WatchStart::kSame : WatchStart::kChanged;
  }

  // Reads nothing: what the system queued of the old file's watch no longer
  // maps to a key, so `TakeReports` drops it, and the swap reports nothing
  // (R6, R12), while other watches' events stay queued.
  std::expected<void, int> Follow(WatchKey key, const std::string &path) {
    if (!watches_.contains(key)) {
      return std::unexpected(ENOENT);
    }
    auto next = Attach(path);
    if (!next) {
      return std::unexpected(next.error());
    }
    Replace(key, std::move(*next));
    return {};
  }

  // Forgets the watch `key`, and the system's watch of its file when no
  // other key shares it.
  void End(WatchKey key) {
    const auto found = watches_.find(key);
    if (found == watches_.end()) {
      return;
    }
    if (Unmap(found->second.wd, key)) {
      ::inotify_rm_watch(inotify_.Get(), found->second.wd);
    }
    watches_.erase(found);
  }

  std::optional<std::string> Path(WatchKey key) {
    const auto found = watches_.find(key);
    if (found == watches_.end()) {
      return std::nullopt;
    }
    Held &held = found->second;
    if (FactsOf(held, false).links == 0) {
      return std::nullopt;
    }
    // Where the file is, when the system's word checks out; else, while a
    // name is left, the last path given (R7).
    if (auto path = VerifiedLinkTarget(held)) {
      held.last_path = *path;
    }
    return held.last_path;
  }

  std::vector<WatchReport> TakeReports() {
    Collect();
    return std::exchange(pending_, {});
  }

 private:
  // Opens the regular file at `path` and watches its inode.
  std::expected<Held, int> Attach(const std::string &path) {
    auto file = OpenPath(path);
    if (!file) {
      return std::unexpected(file.error());
    }
    struct stat info {};
    if (::fstat(file->Get(), &info) != 0) {
      return std::unexpected(errno);
    }
    // A FIFO, a device or a link isn't a file whose bytes change (R5).
    if (!S_ISREG(info.st_mode)) {
      return std::unexpected(EINVAL);
    }
    const int wd = ::inotify_add_watch(
        inotify_.Get(), ProcLink(file->Get()).c_str(), kWatchMask);
    if (wd < 0) {
      return std::unexpected(errno);
    }
    return Held{.file = std::move(*file),
                .identity = {.device = info.st_dev, .inode = info.st_ino},
                .stamp = StampOf(info),
                .wd = wd,
                .last_path = path};
  }

  // Takes `key` off the system's watch `wd`; whether no key is left on it.
  bool Unmap(int wd, WatchKey key) {
    auto &keys = by_wd_[wd];
    std::erase(keys, key);
    if (!keys.empty()) {
      return false;
    }
    by_wd_.erase(wd);
    return true;
  }

  // Gives the watch `key` the file `next`, which is already watched, and ends
  // the system's watch of the file it had unless it is the same inode (the
  // system gives one watch to an inode) or another key shares it.
  void Replace(WatchKey key, Held next) {
    const int old_wd = watches_.at(key).wd;
    if (Unmap(old_wd, key) && old_wd != next.wd) {
      ::inotify_rm_watch(inotify_.Get(), old_wd);
    }
    by_wd_[next.wd].push_back(key);
    watches_.insert_or_assign(key, std::move(next));
  }

  // Reads every event waiting, and turns each into the reports it gives.
  void Collect() {
    std::array<char, kReadBytes> buffer{};
    while (true) {
      const ssize_t length =
          ::read(inotify_.Get(), buffer.data(), buffer.size());
      if (length <= 0) {
        return;
      }
      std::span<const char> events(buffer.data(),
                                   static_cast<std::size_t>(length));
      while (events.size() >= sizeof(inotify_event)) {
        inotify_event event{};
        std::memcpy(&event, events.data(), sizeof event);
        // The name that follows an event, if any, is of no use here.
        events =
            events.subspan(std::min(sizeof event + event.len, events.size()));
        if ((event.mask & IN_Q_OVERFLOW) != 0) {
          CheckAgain();
        } else {
          Handle(event.wd, event.mask);
        }
      }
    }
  }

  // The system's queue overflowed and events were lost: every watch is
  // checked again against its last report (R2).
  void CheckAgain() {
    std::vector<WatchKey> keys;
    keys.reserve(watches_.size());
    for (const auto &[key, held] : watches_) {
      keys.push_back(key);
    }
    for (const WatchKey key : keys) {
      if (const auto held = watches_.find(key); held != watches_.end()) {
        Decided(key, held->second, IN_Q_OVERFLOW);
      }
    }
  }

  // The event `mask` on the system's watch `wd`, for each key that shares it.
  void Handle(int wd, std::uint32_t mask) {
    const auto found = by_wd_.find(wd);
    if (found == by_wd_.end()) {
      return;
    }
    // A report may move a key to another watch, which changes the map.
    const std::vector<WatchKey> keys = found->second;
    for (const WatchKey key : keys) {
      if (const auto held = watches_.find(key);
          held != watches_.end() && held->second.wd == wd) {
        Decided(key, held->second, mask);
      }
    }
  }

  // The event `mask` on the file of the watch `key`.
  void Decided(WatchKey key, Held &held, std::uint32_t mask) {
    if ((mask & IN_MODIFY) != 0) {
      held.modified = true;
    }
    // Only these events can report, so only they cost the system calls that
    // tell the facts.
    if ((mask & (IN_MOVE_SELF | IN_ATTRIB | IN_CLOSE_WRITE | IN_Q_OVERFLOW)) ==
        0) {
      return;
    }
    const bool overflow = (mask & IN_Q_OVERFLOW) != 0;
    const WatchFacts facts = FactsOf(held, overflow);
    const auto kind = Decide(mask, facts);
    if (!kind || !Report(key, held, *kind)) {
      return;
    }
    // A move and a write lost together both show: the table gives the move
    // first, and the write is what differs besides (R2).
    if (overflow && *kind == WatchReport::Kind::kMoved && facts.times_differ) {
      ReportTheWriteToo(key, held, facts);
    }
    FollowTheFileAtThePath(key, held, *kind, facts);
  }

  // After a Moved, the Changed the times alone give.
  void ReportTheWriteToo(WatchKey key, Held &held, WatchFacts facts) {
    facts.path_differs = false;
    if (const auto second = Decide(IN_Q_OVERFLOW, facts)) {
      Report(key, held, *second);
    }
  }

  // Another file took the path (the file lost its last name): the watch
  // follows that file.
  void FollowTheFileAtThePath(WatchKey key, Held &held, WatchReport::Kind kind,
                              const WatchFacts &facts) {
    if (kind == WatchReport::Kind::kChanged && facts.links == 0) {
      const std::string path = held.last_path;
      if (auto next = Attach(path)) {
        Replace(key, std::move(*next));
      }
    }
  }

  // Queues the report of `kind` for the watch `key` and notes it in `held`;
  // false when there is nothing to report.
  bool Report(WatchKey key, Held &held, WatchReport::Kind kind) {
    WatchReport report{.key = key, .kind = kind, .path = {}};
    if (kind == WatchReport::Kind::kMoved) {
      // Moved gives where the file is found now; when it can't be found, or
      // is at the path it was, as when another of its names was renamed,
      // there is nothing to report, and `Path` gives the path (R7).
      auto moved = VerifiedLinkTarget(held);
      if (!moved || *moved == held.last_path) {
        return false;
      }
      held.last_path = *moved;
      report.path = std::move(*moved);
    }
    held.modified = false;
    // What an overflow compares is the file as of this report.
    if (struct stat info{}; ::fstat(held.file.Get(), &info) == 0) {
      held.stamp = StampOf(info);
    }
    if (kind == WatchReport::Kind::kDeleted) {
      held.gone_reported = true;
    }
    pending_.push_back(std::move(report));
    return true;
  }

  // The path the link of the file's descriptor gives, only where `lstat` finds
  // the watched file (its device and inode): the link of a file with no such
  // name left reads `... (deleted)`, and a file may be made at that name
  // (R7).
  static std::optional<std::string> VerifiedLinkTarget(const Held &held) {
    auto target = LinkTarget(held.file.Get());
    struct stat there {};
    if (!target || ::lstat(target->c_str(), &there) != 0 ||
        !S_ISREG(there.st_mode) ||
        (Identity{.device = there.st_dev, .inode = there.st_ino} !=
         held.identity)) {
      return std::nullopt;
    }
    return target;
  }

  // What is known of the file now (R2's table). After an overflow, also what
  // differs from the last report.
  static WatchFacts FactsOf(const Held &held, bool overflow) {
    struct stat info {};
    struct stat there {};
    const bool described = ::fstat(held.file.Get(), &info) == 0;
    WatchFacts facts{
        .links = described ? info.st_nlink : 1,
        .file_at_last_path = ::lstat(held.last_path.c_str(), &there) == 0 &&
                             S_ISREG(there.st_mode),
        .modified = held.modified,
        .gone_reported = held.gone_reported};
    if (overflow) {
      const auto found = VerifiedLinkTarget(held);
      facts.path_differs = found && *found != held.last_path;
      facts.times_differ = described && StampOf(info) != held.stamp;
    }
    return facts;
  }

  kit::UniqueFd inotify_;
  std::unordered_map<WatchKey, Held> watches_;
  std::unordered_map<int, std::vector<WatchKey>> by_wd_;
  std::vector<WatchReport> pending_;
};

SysFileWatcher::SysFileWatcher(std::unique_ptr<Impl> impl)
    : impl_(std::move(impl)) {}

SysFileWatcher::~SysFileWatcher() = default;

std::expected<std::unique_ptr<SysFileWatcher>, int> SysFileWatcher::Open() {
  // Non-blocking, so reading the reports never waits (R4).
  kit::UniqueFd inotify(::inotify_init1(IN_NONBLOCK | IN_CLOEXEC));
  if (!inotify.Valid()) {
    return std::unexpected(errno);
  }
  return std::unique_ptr<SysFileWatcher>(
      new SysFileWatcher(std::make_unique<Impl>(std::move(inotify))));
}

int SysFileWatcher::Descriptor() const { return impl_->Descriptor(); }

std::expected<WatchStart, int> SysFileWatcher::Watch(const std::string &path,
                                                     Identity identity,
                                                     WatchKey key) {
  return impl_->Watch(path, identity, key);
}

std::expected<void, int> SysFileWatcher::Follow(WatchKey key,
                                                const std::string &path) {
  return impl_->Follow(key, path);
}

std::optional<std::string> SysFileWatcher::Path(WatchKey key) {
  return impl_->Path(key);
}

void SysFileWatcher::End(WatchKey key) { impl_->End(key); }

std::vector<WatchReport> SysFileWatcher::TakeReports() {
  return impl_->TakeReports();
}

}  // namespace solibre::fileoperations
