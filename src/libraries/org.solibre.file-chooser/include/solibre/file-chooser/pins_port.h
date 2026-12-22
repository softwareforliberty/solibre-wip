// The pinned folders' port (files-app R19, R20; pinned-folders R36;
// file-libraries R4): what keeps the pinned folders, which an app hands the
// chooser's windows. The app's edge implements it over the pinned-places
// service's client; the library names neither. Pure.
#ifndef SOLIBRE_FILE_CHOOSER_PINS_PORT_H_
#define SOLIBRE_FILE_CHOOSER_PINS_PORT_H_

#include <cstdint>
#include <expected>
#include <functional>
#include <string>
#include <vector>

namespace solibre::filechooser {

/// Why the pinned folders' service refused a request (pinned-folders R1 to
/// R4).
enum class PinRefusal : std::uint8_t {
  /// The path is not a pin path.
  kInvalidPath,
  /// 16 folders are pinned and the path is not one of them.
  kFull,
};

/// What keeps the pinned folders (files-app R19, R20; pinned-folders R36):
/// the four requests of the pinned-places service, the list it last gave and
/// a listener of its changes.
class PinStore {
 public:
  PinStore() = default;
  PinStore(const PinStore &) = delete;
  PinStore &operator=(const PinStore &) = delete;
  PinStore(PinStore &&) = delete;
  PinStore &operator=(PinStore &&) = delete;
  virtual ~PinStore() = default;

  /// The pinned folders last heard or asked for, in order: a plain read.
  [[nodiscard]] virtual const std::vector<std::string> &Pinned() const = 0;
  /// Each of the four gives whether `Pinned()` changed, or the refusal; a
  /// refusal sends nothing.
  [[nodiscard]] virtual std::expected<bool, PinRefusal> Pin(
      const std::string &path) = 0;
  /// Asks that `path` no longer be pinned.
  [[nodiscard]] virtual std::expected<bool, PinRefusal> Unpin(
      const std::string &path) = 0;
  /// Asks that the pin at `from` become the pin at `to`, as a renamed folder
  /// is followed.
  [[nodiscard]] virtual std::expected<bool, PinRefusal> Follow(
      const std::string &from, const std::string &to) = 0;
  /// Asks that the pin at `path` be dropped because its folder is gone.
  [[nodiscard]] virtual std::expected<bool, PinRefusal> Drop(
      const std::string &path) = 0;
  /// Adds a listener of the changes that don't come from this store's own
  /// requests, called in the order added. A listener lasts as long as the
  /// store, which may outlive its caller: one that captures anything shorter
  /// lived must check that it is still there before it uses it.
  virtual void OnChanged(std::function<void()> listener) = 0;
};

}  // namespace solibre::filechooser

#endif  // SOLIBRE_FILE_CHOOSER_PINS_PORT_H_
