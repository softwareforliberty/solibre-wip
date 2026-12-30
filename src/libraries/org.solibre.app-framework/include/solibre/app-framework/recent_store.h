// Where an app's recent documents are kept (file-tracking R26, R27).
#ifndef SOLIBRE_APP_FRAMEWORK_RECENT_STORE_H_
#define SOLIBRE_APP_FRAMEWORK_RECENT_STORE_H_

#include <memory>
#include <string>
#include <vector>

#include <solibre/app-framework/export.h>
#include <solibre/toolkit/application.h>

namespace solibre::appframework {

/// Holds the list of recent documents between runs.
class SOLIBRE_APP_FRAMEWORK_EXPORT RecentStore {
 public:
  RecentStore() = default;
  virtual ~RecentStore() = default;
  RecentStore(const RecentStore &) = delete;
  RecentStore &operator=(const RecentStore &) = delete;
  RecentStore(RecentStore &&) = delete;
  RecentStore &operator=(RecentStore &&) = delete;

  /// The paths held, newest first; none when nothing readable is held.
  [[nodiscard]] virtual std::vector<std::string> Load() = 0;
  /// Replaces what is held with `paths`; false when it can't be, the old
  /// list then still held.
  [[nodiscard]] virtual bool Store(const std::vector<std::string> &paths) = 0;
};

/// The store of `application`'s state folder (R27), or, when the app has no
/// id, an id holding `/` or starting with `.`, or the system names no valid
/// edition, one that holds the list in memory for the run.
[[nodiscard]] SOLIBRE_APP_FRAMEWORK_EXPORT std::unique_ptr<RecentStore>
MakeRecentStore(const toolkit::Application &application);

}  // namespace solibre::appframework

#endif  // SOLIBRE_APP_FRAMEWORK_RECENT_STORE_H_
