// A file watcher whose descriptor is readable while a report waits, over the
// file-operations library's fake (file-tracking R4): for a test that runs the
// controller's loop, which wakes on the descriptor.
#ifndef TESTS_ORG_SOLIBRE_APP_FRAMEWORK_SUPPORT_PIPED_WATCHER_H_
#define TESTS_ORG_SOLIBRE_APP_FRAMEWORK_SUPPORT_PIPED_WATCHER_H_

#include <expected>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/cxx/pipe.h"
#include "../../../org.solibre.file-operations/tests/support/fake_watcher.h"
#include "solibre/file-operations/ports.h"
#include "solibre/file-operations/watcher.h"

namespace solibre::appframework::testing {

// The fake inside is a bundle of what the test sets and reads.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
class PipedWatcher final : public fileoperations::FileWatcher {
 public:
  [[nodiscard]] int Descriptor() const override { return pipe_.Descriptor(); }

  [[nodiscard]] std::expected<fileoperations::WatchStart, int> Watch(
      const std::string &path, fileoperations::Identity identity,
      fileoperations::WatchKey key) override {
    identities[key] = identity;
    return fake.Watch(path, identity, key);
  }

  [[nodiscard]] std::expected<void, int> Follow(
      fileoperations::WatchKey key, const std::string &path) override {
    return fake.Follow(key, path);
  }

  [[nodiscard]] std::optional<std::string> Path(
      fileoperations::WatchKey key) override {
    return fake.Path(key);
  }

  void End(fileoperations::WatchKey key) override { fake.End(key); }

  [[nodiscard]] std::vector<fileoperations::WatchReport> TakeReports()
      override {
    auto taken = fake.TakeReports();
    if (waiting_ && !taken.empty()) {
      pipe_.Take();
      waiting_ = false;
    }
    return taken;
  }

  /// Queues a report, which makes the descriptor readable.
  void Report(fileoperations::WatchReport report) {
    if (!waiting_) {
      pipe_.Put();
      waiting_ = true;
    }
    fake.queued.push_back(std::move(report));
  }

  fileoperations::fakes::FakeFileWatcher fake;
  /// The identity each key was last watched with.
  std::map<fileoperations::WatchKey, fileoperations::Identity> identities;

 private:
  solibre::testing::Pipe pipe_;
  bool waiting_ = false;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

}  // namespace solibre::appframework::testing

#endif  // TESTS_ORG_SOLIBRE_APP_FRAMEWORK_SUPPORT_PIPED_WATCHER_H_
