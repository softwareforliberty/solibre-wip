// The vocabulary of the pinned folders that the client library's public
// header re-exports: why a request is refused and the list's limits. Pure; no
// system call.
#ifndef SOLIBRE_PINNED_PLACES_CORE_PIN_TYPES_H_
#define SOLIBRE_PINNED_PLACES_CORE_PIN_TYPES_H_

#include <cstddef>
#include <cstdint>

namespace solibre::pinned_places {

/// Why a request is refused (R1 to R4).
enum class Refusal : std::uint8_t {
  /// A path is not a pin path.
  kInvalidPath,
  /// The list holds the most pins and the path is not one of them.
  kFull,
};

/// The most pins the list holds.
inline constexpr std::size_t kMostPins = 16;

/// The most bytes a pin path has.
inline constexpr std::size_t kMostPinBytes = 1024;

}  // namespace solibre::pinned_places

#endif  // SOLIBRE_PINNED_PLACES_CORE_PIN_TYPES_H_
