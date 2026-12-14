// The `Files` port over the real disk: every path is walked from a scope
// root's descriptor with `openat` and `O_NOFOLLOW` (R20, R22).
#ifndef SOLIBRE_CONFIG_SERVICE_SYS_CONFIG_FILES_H_
#define SOLIBRE_CONFIG_SERVICE_SYS_CONFIG_FILES_H_

#include <unistd.h>

#include <expected>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "kit/unique_fd.h"
#include "service/core/layout.h"
#include "service/core/ports.h"
#include "service/sys/tree.h"

namespace solibre::config {

class ConfigFiles : public Files {
 public:
  /// Makes a file's bytes durable; `::fsync` outside the tests.
  using SyncFn = std::function<int(int)>;

  /// The files under the roots `layout` names, walked and repaired by `tree`.
  /// Both must outlive it. It opens a root afresh on each call, so a root
  /// that comes back is found (R40).
  ConfigFiles(const Layout &layout, const Tree &tree, SyncFn sync = ::fsync)
      : layout_(layout), tree_(tree), sync_(std::move(sync)) {}

  std::expected<Prepared, FileFailure> Prepare(const Address &address) override;
  std::expected<FileText, FileFailure> Read(const Address &address) override;
  std::expected<std::string, FileFailure> MoveAside(
      const Address &address) override;
  std::optional<Source> FindSource(const Address &address) override;
  std::expected<Stamp, FileFailure> Write(const Address &address,
                                          std::string_view text) override;
  std::vector<std::expected<Stamp, FileFailure>> Flush(
      std::span<const PendingWrite> batch) override;
  std::optional<Stamp> StampOf(const Address &address) override;
  std::vector<std::string> StoredNames(const Address &address) override;

 private:
  /// Opens the scope's root afresh.
  [[nodiscard]] std::expected<kit::UniqueFd, int> OpenRoot(
      const Address &address) const;
  /// Opens the version folder without repairing anything.
  [[nodiscard]] std::expected<kit::UniqueFd, int> OpenVersionFolder(
      const Address &address) const;

  // The layout and the walk outlive the files, which `main.cc` makes from them.
  // NOLINTBEGIN(cppcoreguidelines-avoid-const-or-ref-data-members)
  const Layout &layout_;
  const Tree &tree_;
  // NOLINTEND(cppcoreguidelines-avoid-const-or-ref-data-members)
  /// Flushes a descriptor to the disk: `::fsync`, or a test's own.
  SyncFn sync_;
};

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_SERVICE_SYS_CONFIG_FILES_H_
