// What the core keeps of each found app (desktop R9, R13 to R21): one run
// state, the process the helper's reply named, the menus it declared, and
// the focused app. The windows, connections and not-responding flags have
// other owners, which the caller reads and passes in when this decides. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_APP_MODEL_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_APP_MODEL_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "document_format.h"
#include "found_apps.h"
#include "menu_shortcuts.h"
#include "scene/menus.h"

namespace solibre::display {

/// Where an app is in its run, as the desktop and the record see it. A
/// pending start (from `start-bundle` until the helper's reply) is
/// `kPending`; a started app with no window shown yet is `kStarting`.
enum class RunState : std::uint8_t {
  kStopped,
  kPending,
  kStarting,
  kRunning,
  kNotResponding
};

/// One found app as the desktop and the record see it.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the feed and the record read.
struct AppView {
  RunState state = RunState::kStopped;
  std::size_t windows = 0;
  std::int32_t pid = 0;
  bool focused = false;
  friend bool operator==(const AppView &, const AppView &) = default;
};

/// What the others own of an app, which the model's snapshot is given.
struct AppFacts {
  std::size_t windows = 0;
  bool not_responding = false;
};

/// The focused app, as the desktop is told: its index (or none) and whether
/// it handles Settings. Its menus pass through the core as the app's worker
/// sends them.
struct FocusedView {
  std::optional<std::size_t> app;
  bool settings = false;
  friend bool operator==(const FocusedView &, const FocusedView &) = default;
};

/// Every found app's view, in dock order, and the focused app's.
struct AppsView {
  std::vector<AppView> apps;
  FocusedView focused;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What activating an app asks of the caller (R17, R13).
enum class Activation : std::uint8_t {
  kNothing,
  kStart,
  /// The app is stopped and the core holds the most app connections it may.
  kAtLimit,
  kRaise,
  kReopen
};

/// What quitting an app asks of the caller (R19).
enum class QuitAction : std::uint8_t { kNothing, kQuit, kForceQuit };

class AppModel {
 public:
  explicit AppModel(FoundApps apps)
      : apps_(std::move(apps)), runs_(apps_.Size()) {}

  [[nodiscard]] const FoundApps &Apps() const { return apps_; }
  [[nodiscard]] std::size_t Size() const { return apps_.Size(); }

  /// The first found app in dock order whose manifest opens `format`, or none
  /// (text-editor R14, spreadsheet R31).
  [[nodiscard]] std::optional<std::size_t> Opener(DocumentFormat format) const;

  /// R17: what activating the app does, given its window count now and
  /// whether the core holds the most app connections (R13).
  [[nodiscard]] Activation Activate(std::size_t index, std::size_t windows,
                                    bool at_app_limit) const;

  /// The start was asked of the helper; the reply gave the process, or
  /// failed.
  void StartSent(std::size_t index);
  void Started(std::size_t index, std::int32_t pid);
  void StartFailed(std::size_t index);
  /// The process `pid` ended: the app it was the current run's of, if one.
  /// A pid of an earlier run, or of no app, changes nothing.
  [[nodiscard]] std::optional<std::size_t> Ended(std::int32_t pid);

  /// The app showed a window: the first of a run ends `starting`.
  void WindowShown(std::size_t index);

  /// Whether a process of the app's current run exists.
  [[nodiscard]] bool Running(std::size_t index) const;
  [[nodiscard]] std::int32_t Pid(std::size_t index) const;
  /// The pids of the apps that run, in dock order, for a claim.
  [[nodiscard]] std::vector<std::int32_t> Pids() const;

  /// R19: what quitting does, `responsive` being false when the app's
  /// connection has ended or its worker says it is not responding.
  [[nodiscard]] QuitAction Quit(std::size_t index, bool responsive) const;

  /// The focused app (R15, R16).
  void Focused(std::optional<std::size_t> index) { focused_ = index; }
  [[nodiscard]] std::optional<std::size_t> Focused() const { return focused_; }

  /// Whether the app's run declared it handles Settings (R22); a run's end
  /// takes it.
  [[nodiscard]] bool Settings(std::size_t index) const;
  void SetSettings(std::size_t index, bool handles);
  /// The shortcuts of the app's enabled menu items, which the batches of its
  /// menu sets build as they pass; a run's end takes them.
  [[nodiscard]] const MenuShortcuts &Shortcuts(std::size_t index) const;
  [[nodiscard]] MenuShortcuts &Shortcuts(std::size_t index);

  /// The apps as the desktop and the record see them, given each one's
  /// window count and whether its worker says it is not responding, in dock
  /// order.
  [[nodiscard]] AppsView Snapshot(std::span<const AppFacts> facts) const;

 private:
  enum class Run : std::uint8_t { kStopped, kPending, kStarting, kRunning };

  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  // A plain record that the model alone reads.
  struct Slot {
    Run run = Run::kStopped;
    std::int32_t pid = 0;
    bool settings = false;
    MenuShortcuts shortcuts;
  };
  // NOLINTEND(misc-non-private-member-variables-in-classes)

  FoundApps apps_;
  std::vector<Slot> runs_;
  std::optional<std::size_t> focused_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_APP_MODEL_H_
