// The startup file and the order the apps start in (scene-workers R20; desktop
// R32, Startup file). Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_STARTUP_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_STARTUP_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace solibre::display {

/// How many nodes a startup file may hold, and a title's size in bytes.
inline constexpr std::size_t kMaxStartupClients = 8;
inline constexpr std::size_t kMaxStartupTitle = 64;

/// What a node of the file asks for: the `desktop`, a `test-client` with its
/// title, or an `app` with its id (desktop Startup file).
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the model reads.
struct StartupEntry {
  enum class Kind { kDesktop, kTestClient, kApp };
  Kind kind = Kind::kTestClient;
  /// The title of a test client, or the id of an app; empty for the desktop.
  std::string text;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The file's nodes, in order: `desktop` once, each `test-client "<title>"`
/// and each `app "<id>"` once. A missing file (no text) names none; the
/// problem of an invalid one is the parser's message or `invalid startup
/// file`.
[[nodiscard]] std::expected<std::vector<StartupEntry>, std::string>
ReadStartupFile(std::optional<std::string_view> text);

/// When each app starts: the first at once, and each next once the previous
/// one's first window is shown or 5 seconds after it was started.
class StartupQueue {
 public:
  using Millis = std::int64_t;

  /// How long a client has to show its first window before the next starts.
  static constexpr Millis kPatience = 5000;

  explicit StartupQueue(std::vector<StartupEntry> entries)
      : entries_(std::move(entries)) {}

  /// The entry to start now, if its turn has come, and its index.
  struct Due {
    std::size_t index = 0;
    StartupEntry entry;
  };
  [[nodiscard]] std::optional<Due> Next(Millis now);

  /// The entry at the index, or nothing for an index past the last.
  [[nodiscard]] const StartupEntry *At(std::size_t index) const {
    return index < entries_.size() ? &entries_[index] : nullptr;
  }

  /// The app started last has shown its first window.
  void FirstWindowShown() { shown_ = true; }

  /// When the next app's turn comes by time, if one waits on it.
  [[nodiscard]] std::optional<Millis> NextDeadline() const;

 private:
  std::vector<StartupEntry> entries_;
  std::size_t started_ = 0;
  Millis started_at_ = 0;
  bool shown_ = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_STARTUP_H_
