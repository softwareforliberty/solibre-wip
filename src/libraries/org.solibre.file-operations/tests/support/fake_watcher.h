// A fake of the file watcher port for the tests of the apps' cores
// (file-tracking R1, R30, R32): the test queues the reports and sets the
// paths, and the fake notes what the code under test asked of it.
#ifndef SOLIBRE_FILE_OPERATIONS_TESTS_SUPPORT_FAKE_WATCHER_H_
#define SOLIBRE_FILE_OPERATIONS_TESTS_SUPPORT_FAKE_WATCHER_H_

#include <cerrno>
#include <expected>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <solibre/file-operations/ports.h>
#include <solibre/file-operations/watcher.h>

namespace solibre::fileoperations::fakes {

// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
// Plain values that a test sets and reads.

/// A watcher that watches nothing by itself. `Watch` gives `start`, or the
/// error in `refusing` once; the reports a test queues in `queued` come out
/// of `TakeReports`; `paths` is what `Path` gives.
class FakeFileWatcher final : public FileWatcher {
 public:
  /// What the next `Watch` finds at its path.
  WatchStart start = WatchStart::kSame;
  /// When set, the next `Watch` or `Follow` fails with it, once.
  std::optional<int> refusing;
  /// The reports `TakeReports` gives next.
  std::vector<WatchReport> queued;
  /// What `Path` gives for each key.
  std::map<WatchKey, std::string> paths;
  /// The keys watched now, with the path each was asked for.
  std::map<WatchKey, std::string> watched;
  /// The keys `Follow` was called for, in order.
  std::vector<WatchKey> followed;
  /// The keys `End` was called for, in order.
  std::vector<WatchKey> ended;

  /// No descriptor: a test has no event loop to wait on.
  [[nodiscard]] int Descriptor() const override { return -1; }

  [[nodiscard]] std::expected<WatchStart, int> Watch(const std::string &path,
                                                     Identity /*identity*/,
                                                     WatchKey key) override {
    if (const auto failure = Refused()) {
      return std::unexpected(*failure);
    }
    watched[key] = path;
    paths[key] = path;
    return start;
  }

  [[nodiscard]] std::expected<void, int> Follow(
      WatchKey key, const std::string &path) override {
    if (!watched.contains(key)) {
      return std::unexpected(ENOENT);
    }
    if (const auto failure = Refused()) {
      return std::unexpected(*failure);
    }
    followed.push_back(key);
    watched[key] = path;
    paths[key] = path;
    return {};
  }

  [[nodiscard]] std::optional<std::string> Path(WatchKey key) override {
    const auto found = paths.find(key);
    if (found == paths.end() || !watched.contains(key)) {
      return std::nullopt;
    }
    return found->second;
  }

  void End(WatchKey key) override {
    ended.push_back(key);
    watched.erase(key);
  }

  [[nodiscard]] std::vector<WatchReport> TakeReports() override {
    return std::exchange(queued, {});
  }

 private:
  std::optional<int> Refused() { return std::exchange(refusing, std::nullopt); }
};

// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

}  // namespace solibre::fileoperations::fakes

#endif  // SOLIBRE_FILE_OPERATIONS_TESTS_SUPPORT_FAKE_WATCHER_H_
