// The startup file and the order the test clients start in (R20, Startup
// file). Pure.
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

/// How many clients a startup file may name, and a title's size in bytes.
inline constexpr std::size_t kMaxStartupClients = 8;
inline constexpr std::size_t kMaxStartupTitle = 64;

/// The titles of the file's `test-client` nodes, in order. A missing file
/// (no text) names none; the problem of an invalid one is the parser's message
/// or `invalid startup file`.
[[nodiscard]] std::expected<std::vector<std::string>, std::string>
ReadStartupFile(std::optional<std::string_view> text);

/// When each client starts: the first at once, and each next once the previous
/// one's first window is shown or 5 seconds after it was started.
class StartupQueue {
 public:
  using Millis = std::int64_t;

  /// How long a client has to show its first window before the next starts.
  static constexpr Millis kPatience = 5000;

  explicit StartupQueue(std::vector<std::string> titles)
      : titles_(std::move(titles)) {}

  /// The entry to start now, if its turn has come: its index and title.
  struct Entry {
    std::size_t index = 0;
    std::string title;
  };
  [[nodiscard]] std::optional<Entry> Next(Millis now);

  /// The title of the entry, or nothing for an index past the last.
  [[nodiscard]] const std::string *Title(std::size_t index) const {
    return index < titles_.size() ? &titles_[index] : nullptr;
  }

  /// The client started last has shown its first window.
  void FirstWindowShown() { shown_ = true; }

  /// When the next client's turn comes by time, if one waits on it.
  [[nodiscard]] std::optional<Millis> NextDeadline() const;

 private:
  std::vector<std::string> titles_;
  std::size_t started_ = 0;
  Millis started_at_ = 0;
  bool shown_ = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_STARTUP_H_
