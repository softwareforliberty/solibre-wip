// What the core keeps of each app connection for as long as it holds it
// (R17, R23, R47): the session number of its next worker, its recent crashes,
// its current worker, and the windows its new worker has yet to create again.
// Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_APPS_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_APPS_H_

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <vector>

#include "windows.h"

namespace solibre::display {

/// A window id the new worker's app has to create again, and when it is
/// removed if it hasn't.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain pair that the table and the model read.
struct Awaited {
  std::uint32_t window = 0;
  std::int64_t deadline = 0;
};

struct AppState {
  /// The process the connection came from, which R47's `keeps failing`
  /// names.
  std::int32_t peer_pid = 0;
  /// The workers started for this app so far: R23's `session` for the next.
  std::uint32_t sessions = 0;
  /// When the last four workers crashed, oldest first (R47).
  std::deque<std::int64_t> crashes;
  std::optional<WorkerId> worker;
  std::vector<Awaited> awaited;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

class AppTable {
 public:
  using Millis = std::int64_t;

  /// App connections the core holds at most (R17).
  static constexpr std::size_t kMaxApps = 16;
  /// A window the new worker must create again within this long (R47).
  static constexpr Millis kRecreate = 5000;
  /// The crashes (the last of them one more than R47 allows) and the time
  /// they must fall in.
  static constexpr std::size_t kCrashLimit = 4;
  static constexpr Millis kCrashWindow = 60000;

  /// Holds a new app connection from the process `peer_pid` and gives its
  /// id; nothing at the limit.
  [[nodiscard]] std::optional<AppId> Add(std::int32_t peer_pid);
  [[nodiscard]] AppState *Find(AppId app);
  [[nodiscard]] const AppState *Find(AppId app) const;
  void Remove(AppId app) { apps_.erase(app); }
  [[nodiscard]] std::size_t Size() const { return apps_.size(); }

  /// The `session` number for the app's next worker, which counts it.
  [[nodiscard]] std::uint32_t NextSession(AppId app);

  /// Records a crash at `now`; true when it is the fourth within 60 seconds
  /// of the first of three (R47). Only the last four are kept.
  [[nodiscard]] bool RecordCrash(AppId app, Millis now);

  /// Starts the 5 seconds for each of the windows to be created again.
  void AwaitWindows(AppId app, const std::vector<std::uint32_t> &windows,
                    Millis now);
  /// The window was created again, or is gone: it is no longer awaited.
  void Recreated(AppId app, std::uint32_t window);

  /// The windows whose time has come, removed from what is awaited.
  struct Expired {
    AppId app = 0;
    std::uint32_t window = 0;
  };
  [[nodiscard]] std::vector<Expired> TakeExpired(Millis now);

  /// The earliest deadline of any awaited window.
  [[nodiscard]] std::optional<Millis> NextDeadline() const;

 private:
  AppId next_ = 1;
  std::map<AppId, AppState> apps_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_APPS_H_
