// The recent store over an app's state folder (file-tracking R26, R27): the
// file `recent.kdl` read whole and replaced whole, with every folder reached
// one `openat` at a time and no link followed.
#ifndef SOLIBRE_APP_FRAMEWORK_SYS_SYSTEM_RECENT_STORE_H_
#define SOLIBRE_APP_FRAMEWORK_SYS_SYSTEM_RECENT_STORE_H_

#include <sys/types.h>

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <solibre/app-framework/recent_store.h>

namespace solibre::appframework::detail {

/// The store of the file `recent.kdl` in `folder`, an absolute path whose
/// last folder must belong to `owner`.
class SystemRecentStore final : public RecentStore {
 public:
  SystemRecentStore(std::string folder, uid_t owner);

  /// The paths of `recent.kdl`: none when the folder or the file isn't there,
  /// the folder isn't `owner`'s, or the file isn't a regular file of at most
  /// 64 KiB. A link is followed at no step, and an open never blocks.
  [[nodiscard]] std::vector<std::string> Load() override;
  /// Makes the folders that are missing, mode 0700, the last one too, and
  /// replaces `recent.kdl` with a 0600 temporary file renamed over it, both
  /// relative to the folder's descriptor. False, the old file held, when any
  /// step fails.
  [[nodiscard]] bool Store(const std::vector<std::string> &paths) override;

 private:
  std::string folder_;
  uid_t owner_;
};

/// The state folder of the app `app_id` in `edition` of the built-in user.
[[nodiscard]] std::string StateFolder(std::string_view edition,
                                      std::string_view app_id);

/// The store of the state folder of `app_id` in `edition`, for the user the
/// program runs as.
[[nodiscard]] std::unique_ptr<RecentStore> MakeStateRecentStore(
    std::string_view edition, std::string_view app_id);

/// The edition id the kernel command line in the file at `path` names; empty
/// when it names none or the file can't be read.
[[nodiscard]] std::string EditionInFile(const std::string &path);

/// The running system's edition id.
[[nodiscard]] std::string SystemEdition();

}  // namespace solibre::appframework::detail

#endif  // SOLIBRE_APP_FRAMEWORK_SYS_SYSTEM_RECENT_STORE_H_
