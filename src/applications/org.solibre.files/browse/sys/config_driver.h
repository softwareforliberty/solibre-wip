// The config library, driven by hand for Files' two configs and Text Editor's
// (files-app R19, R29): the toolkit's loop can't watch a descriptor, so the
// open, the wait for the first values, the dispatches and the flush at the end
// are written once here, and each config edge keeps only its schema's mapping.
//
// This is the only file of Files that names the config library, and the one
// place that opens it through `detail::Internal`, behind `OpenAt`, which the
// tests use to reach a scripted service. The way out is a public test seam in
// `config.h` that opens the library at a given socket, after which
// `sys/internal.h` leaves this file.
#ifndef SOLIBRE_FILES_SYS_CONFIG_DRIVER_H_
#define SOLIBRE_FILES_SYS_CONFIG_DRIVER_H_

#include <poll.h>  // NOLINT(misc-include-cleaner): musl and glibc both have it.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "config.h"  // IWYU pragma: export
#include "sys/internal.h"

namespace solibre::files {

/// The app id of Files' configs, which Text Editor's Save and Open windows
/// open `sidebar` under too.
inline constexpr std::string_view kFilesApp = "org.solibre.files";

/// The config of struct `T`, from the config service. Used from the thread of
/// the event loop alone.
template <class T>
class ConfigDriver {
 public:
  /// Opens the config `name` of `org.solibre.files` with `schema`. When the
  /// library refuses, for any reason, says so on standard error in a line, and
  /// gives a driver that holds its values in memory only, has no descriptor,
  /// is synced at once and stores nothing.
  [[nodiscard]] static ConfigDriver Open(std::string_view name,
                                         const config::Schema<T> &schema) {
    return ConfigDriver(name, config::Config<T>::Open(Options(name), schema));
  }

  /// As `Open`, to the config service at `socket_path`: the seam the tests use
  /// to reach a scripted service.
  [[nodiscard]] static ConfigDriver OpenAt(std::string_view name,
                                           const config::Schema<T> &schema,
                                           const std::string &socket_path) {
    return ConfigDriver(name, config::detail::Internal::Open(
                                  Options(name), schema, socket_path));
  }

  /// The time `AwaitFirst` and `Flush` take their deadlines in: milliseconds
  /// on the steady clock.
  [[nodiscard]] static double NowMs() {
    using std::chrono::duration;
    using std::chrono::steady_clock;
    return duration<double, std::milli>(steady_clock::now().time_since_epoch())
        .count();
  }

  /// The values the config holds now: the defaults before any have come, and
  /// what `Set` was given since.
  [[nodiscard]] const T &Values() const {
    return config_ ? config_->Get() : memory_;
  }

  /// Keeps `values`, which are those of `Values()` at once; the service gets
  /// them at the next `Dispatch` due.
  void Set(T values) {
    if (config_) {
      config_->Edit([&values](T &held) { held = std::move(values); });
    } else {
      memory_ = std::move(values);
    }
  }

  /// Does the work that is due, without blocking.
  void Dispatch() {
    if (config_) {
      config_->Dispatch();
    }
  }

  /// Whether the service holds what the config holds. Always true after a
  /// refused `Open`, which has nothing to wait for.
  [[nodiscard]] bool Synced() const { return !config_ || config_->Synced(); }

  /// A descriptor that is readable while `Dispatch` has work; -1 after a
  /// refused `Open`.
  [[nodiscard]] int EventFd() const {
    return config_ ? config_->EventFd() : -1;
  }

  /// Dispatches until the values have arrived from the service, or until
  /// `deadline_ms` on the clock of `NowMs`. Returns at once when they have.
  void AwaitFirst(double deadline_ms) { Settle(deadline_ms); }

  /// Dispatches until the service has every edit, or until `deadline_ms`.
  void Flush(double deadline_ms) { Settle(deadline_ms); }

 private:
  using Opened = std::expected<config::Config<T>, config::Error>;

  static config::Options Options(std::string_view name) {
    return {.app = kFilesApp, .name = name};
  }

  ConfigDriver(std::string_view name, Opened opened) {
    if (opened.has_value()) {
      config_ = std::make_unique<config::Config<T>>(std::move(*opened));
      return;
    }
    const std::string line = "files: cannot keep the " + std::string(name) +
                             " config: " + opened.error().message + "\n";
    std::fputs(line.c_str(), stderr);
  }

  // jscpd:ignore-start (the poll of one descriptor, as the display's is)
  // Waits for the descriptor to be readable for at most `wait_ms`.
  // NOLINTBEGIN(misc-include-cleaner)
  // poll.h is the header musl and glibc both have; the check wants glibc's
  // <sys/poll.h>.
  void WaitReadable(double wait_ms) const {
    pollfd wait{.fd = config_->EventFd(), .events = POLLIN, .revents = 0};
    // Rounded up, so that less than a millisecond left does not spin.
    const double rounded = std::ceil(std::max(wait_ms, 0.0));
    static_cast<void>(::poll(&wait, 1, static_cast<int>(rounded)));
  }
  // NOLINTEND(misc-include-cleaner)
  // jscpd:ignore-end

  void Settle(double deadline_ms) {
    while (config_) {
      config_->Dispatch();
      const double left = deadline_ms - NowMs();
      if (config_->Synced() || left <= 0) {
        return;
      }
      WaitReadable(left);
    }
  }

  // Nothing after a refused `Open`.
  std::unique_ptr<config::Config<T>> config_;
  T memory_{};
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_SYS_CONFIG_DRIVER_H_
