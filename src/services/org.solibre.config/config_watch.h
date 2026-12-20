// The loop watch helper: watches Configs' descriptors on any event loop that
// offers a watch of a descriptor (config R20). It names neither `config.h` nor
// the toolkit, so the library stays below the toolkit (ADR 0026).
#ifndef SOLIBRE_CONFIG_CONFIG_WATCH_H_
#define SOLIBRE_CONFIG_CONFIG_WATCH_H_

#include <concepts>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

/// The config library: the values an app declares, reads, edits and hears of.
namespace solibre::config {

/// A Config as the loop watch helper takes it: its name for the line it says,
/// its descriptor (-1 for an In-memory Config) and its dispatch.
struct WatchedConfig {
  /// The config's name, such as `sidebar`.
  std::string_view name;
  /// The Config's `EventFd()`, or -1.
  int descriptor = -1;
  /// What calls the Config's `Dispatch()`.
  std::function<void()> dispatch;
};

/// An event loop that watches a descriptor with a handler: `Watch` gives a
/// result that is true when the watch was made, and then holds a move-only
/// handle that ends the watch when it is destroyed.
template <class L>
concept EventLoop =
    requires(L &loop, int descriptor, std::function<void()> on_readable) {
      { loop.Watch(descriptor, on_readable).has_value() } -> std::same_as<bool>;
      requires std::move_constructible<
          std::remove_cvref_t<decltype(*loop.Watch(descriptor, on_readable))>>;
    };

/// The watches of a list of Configs on one loop (R20).
template <EventLoop L>
class ConfigWatches {
 public:
  /// Watches each config of `configs` that has a descriptor on `loop`.
  ConfigWatches(L &loop, std::string_view app,
                std::span<const WatchedConfig> configs,
                const std::function<void(const std::string &)> &say) {
    for (const WatchedConfig &config : configs) {
      // An In-memory Config has no descriptor to watch (R9).
      if (config.descriptor < 0) {
        continue;
      }
      auto watch = loop.Watch(config.descriptor, config.dispatch);
      if (watch.has_value()) {
        handles_.push_back(std::move(*watch));
      } else {
        say(std::string(app) + ": cannot watch the " +
            std::string(config.name) + " config");
      }
    }
  }

  ~ConfigWatches() = default;
  /// Takes over the watches of `other`, which has none after.
  ConfigWatches(ConfigWatches &&other) noexcept = default;
  ConfigWatches &operator=(ConfigWatches &&) = delete;
  ConfigWatches(const ConfigWatches &) = delete;
  ConfigWatches &operator=(const ConfigWatches &) = delete;

 private:
  using Handle = std::remove_cvref_t<decltype(*std::declval<L &>().Watch(
      0, std::function<void()>()))>;

  std::vector<Handle> handles_;
};

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_CONFIG_WATCH_H_
