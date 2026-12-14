// The pinned folders' rules (files-app R19, R20): which folders may be pinned,
// the caps, and how the pins follow a folder Files renames or moves to the
// Trash. Pure.
#ifndef SOLIBRE_FILES_CORE_PINS_H_
#define SOLIBRE_FILES_CORE_PINS_H_

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "browse/core/files_ports.h"
#include "browse/core/places.h"
#include "failure.h"

namespace solibre::files {

/// The most folders pinned, and the most bytes of a pinned path (R19).
inline constexpr std::size_t kMostPins = 16;
inline constexpr std::size_t kMostPinBytes = 1024;

/// The pinned folders, in order, kept in a `PinStore`.
class Pins {
 public:
  /// The pins `store` holds, which are kept in it as they change. `store`
  /// outlives it.
  Pins(PinStore &store, Places places);

  /// The pinned folders, in order.
  [[nodiscard]] const std::vector<std::string> &List() const { return paths_; }

  /// Whether Add to Sidebar is enabled for `path`: not valid UTF-8 or not
  /// below the home folder, a place, the Trash or in it, already pinned, or
  /// with 16 pinned, are not. A path over 1,024 bytes is enabled, and `Add`
  /// refuses it.
  [[nodiscard]] bool CanAdd(const std::string &path) const;

  /// Pins `path` as the last folder, when `CanAdd`; a path over 1,024 bytes
  /// gives its failure. A path that can't be added is no failure.
  [[nodiscard]] std::optional<Failure> Add(const std::string &path);

  /// Whether `path` is pinned.
  [[nodiscard]] bool CanRemove(const std::string &path) const;

  /// Unpins `path`; whether it was pinned.
  bool Remove(const std::string &path);

  /// Moves each pin at or below `from` to the same place below `to`, the
  /// folder having been renamed; a pin that would be over 1,024 bytes is
  /// dropped. Whether any changed.
  bool Follow(const std::string &from, const std::string &to);

  /// Unpins each pin at or below `path`, the folder having moved to the Trash.
  /// Whether any was.
  bool RemoveBelow(const std::string &path);

 private:
  // Whether `path` is one of the home folder's six place folders.
  [[nodiscard]] bool IsPlace(const std::string &path) const;
  // Gives the store the list.
  void Keep();

  PinStore *store_;
  Places places_;
  std::vector<std::string> paths_;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_CORE_PINS_H_
