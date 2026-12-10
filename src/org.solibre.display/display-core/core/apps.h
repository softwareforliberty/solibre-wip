// What the core keeps of each app connection for as long as it holds it
// (R17, R23, R47; desktop R7, R13, R14, R17): what it is, the session number
// of its next worker, its recent crashes, its current worker, and the windows
// its new worker has yet to create again. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_APPS_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_APPS_H_

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

#include "crash_count.h"
#include "focus_rules.h"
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
  /// What the connection is: a found app's current run, a stopped found
  /// app's leftover (kept by the windows it still has), the desktop's, or one
  /// the core took on the app socket.
  Connection kind = Connection::kUnidentified;
  /// The found app's place in dock order, for a found app's connection.
  std::size_t index = 0;
  /// The process the connection came from, which R47's `keeps failing`
  /// names.
  std::int32_t peer_pid = 0;
  /// The workers started for this app so far: R23's `session` for the next.
  std::uint32_t sessions = 0;
  /// When the last four workers crashed, oldest first (R47).
  CrashCount crashes;
  /// Whether the found app's manifest holds the theme right, set when the
  /// core makes its connection (system-settings R7).
  bool theme_right = false;
  std::optional<WorkerId> worker;
  std::vector<Awaited> awaited;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

class AppTable {
 public:
  using Millis = std::int64_t;

  /// App connections the core holds at most (R17), the desktop's apart, and
  /// the most of them that no app started (desktop R17).
  static constexpr std::size_t kMaxApps = 16;
  static constexpr std::size_t kMaxUnidentified = 8;
  /// A window the new worker must create again within this long (R47).
  static constexpr Millis kRecreate = 5000;

  /// Holds a new app connection from the process `peer_pid`, of this kind and
  /// for the found app at `index`, and gives its id; nothing at the limit of
  /// 16, which the desktop's is outside, or at 8 unidentified.
  [[nodiscard]] std::optional<AppId> Add(
      std::int32_t peer_pid, Connection kind = Connection::kUnidentified,
      std::size_t index = 0);
  /// The connection of found app `index`'s current run, or the desktop's.
  [[nodiscard]] std::optional<AppId> FoundApp(std::size_t index) const;
  [[nodiscard]] std::optional<AppId> Desktop() const;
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
