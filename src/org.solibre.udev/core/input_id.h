// The ID_INPUT properties of an input device, worked out from its
// capabilities in the order systemd 258's `input_id` builtin decides them
// (R21). Written from the builtin's documented rules and observed results,
// not from its source.
#ifndef SOLIBRE_UDEV_CORE_INPUT_ID_H_
#define SOLIBRE_UDEV_CORE_INPUT_ID_H_

#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

#include "uevent.h"

namespace solibre::udev {

/// The bits of a capability file such as `capabilities/key`.
class Bitmask {
 public:
  Bitmask() = default;
  explicit Bitmask(std::vector<std::uint64_t> words)
      : words_(std::move(words)) {}

  /// Whether bit `bit` is set; bits past the end are clear.
  [[nodiscard]] bool Test(unsigned bit) const;

  /// Whether any bit from `first` to `last`, both included, is set.
  [[nodiscard]] bool TestAny(unsigned first, unsigned last) const;

  /// How many bits from `first` to `last`, both included, are set.
  [[nodiscard]] unsigned Count(unsigned first, unsigned last) const;

 private:
  std::vector<std::uint64_t> words_;  // least significant word first
};

/// Parses a capability file: hexadecimal words of up to 16 digits, most
/// significant first, separated by spaces. An unreadable word makes the
/// whole mask empty.
[[nodiscard]] Bitmask ParseBitmask(std::string_view text);

/// The capabilities of a device: its `capabilities/*` files, its
/// `properties`, and the bus its `id/bustype` names.
struct Capabilities {
  Bitmask ev;
  Bitmask key;
  Bitmask rel;
  Bitmask abs;
  Bitmask sw;
  Bitmask props;
  std::uint16_t bustype = 0;
};

/// Gives `ID_INPUT` and the `ID_INPUT_*` properties of the capabilities, each
/// with the value `1`, in the order the builtin sets them.
/// `ID_INPUT_WIDTH_MM` and `ID_INPUT_HEIGHT_MM` are never set: they need the
/// device opened.
[[nodiscard]] Properties InputIdProperties(const Capabilities &capabilities);

}  // namespace solibre::udev

#endif  // SOLIBRE_UDEV_CORE_INPUT_ID_H_
