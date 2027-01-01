// The pinned folders' rules (files-app R19, R20; files-whole-filesystem R8):
// which folders may be pinned, the caps, and how the pins follow a folder Files
// renames or moves to the Trash. Pure.
#ifndef SOLIBRE_FILES_CORE_PINS_H_
#define SOLIBRE_FILES_CORE_PINS_H_

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <expected>

#include <solibre/file-operations/places.h>

#include <solibre/file-chooser/pins_port.h>

namespace solibre::files {

/// The most folders pinned, and the most bytes of a pinned path (R19).
inline constexpr std::size_t kMostPins = 16;
inline constexpr std::size_t kMostPinBytes = 1024;

/// The refusal of a path over the most bytes, which the store gives: the
/// display name of the folder, for the line that says so.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value.
struct PinTooLong {
  std::string name;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The rules for the pinned folders, which a `PinStore` holds: it keeps no list
/// of its own, and each change is a request to the store (pinned-folders R36).
class Pins {
 public:
  /// The pins `store` holds. `store` outlives it.
  Pins(filechooser::PinStore &store, fileoperations::Places places);

  /// The pinned folders, in order.
  [[nodiscard]] const std::vector<std::string> &List() const;

  /// Whether Add to Sidebar is enabled for `path`: not valid UTF-8, not plain
  /// (absolute, without `.`, `..` or empty segments), `/`, the home folder, a
  /// place, the Trash or in it, already pinned, or with 16 pinned, are not;
  /// a folder anywhere else is (files-whole-filesystem R8). A path over 1,024
  /// bytes is enabled, and `Add` refuses it.
  [[nodiscard]] bool CanAdd(const std::string &path) const;

  /// Sends `pin` of `path`, when `CanAdd`; the store's refusal of a path over
  /// 1,024 bytes gives its refusal. A path that can't be added, or another
  /// refusal, is no failure.
  [[nodiscard]] std::expected<void, PinTooLong> Add(const std::string &path);

  /// Whether `path` is pinned.
  [[nodiscard]] bool CanRemove(const std::string &path) const;

  /// Sends `unpin` of `path` when it is pinned; whether the list changed.
  bool Remove(const std::string &path);

  /// Sends `follow` when a pin is at or below `from`, the folder having been
  /// renamed to `to`. Whether the list changed; a refusal changes nothing and
  /// is no failure.
  bool Follow(const std::string &from, const std::string &to);

  /// Sends `drop` when a pin is at or below `path`, the folder having moved to
  /// the Trash. Whether the list changed.
  bool RemoveBelow(const std::string &path);

  /// Adds `listener`, called when the list changes other than by this
  /// object's own requests.
  void OnChanged(std::function<void()> listener);

 private:
  // Whether `path` is one of the home folder's six place folders.
  [[nodiscard]] bool IsPlace(const std::string &path) const;
  // Whether a pin is at or below `folder`.
  [[nodiscard]] bool AnyAtOrBelow(const std::string &folder) const;

  filechooser::PinStore *store_;
  fileoperations::Places places_;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_CORE_PINS_H_
