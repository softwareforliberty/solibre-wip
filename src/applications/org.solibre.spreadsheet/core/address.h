// A cell's address (spreadsheet Definitions, R4): column `A` to `Z`, row 1 to
// 1000. Pure.
#ifndef SOLIBRE_SPREADSHEET_CORE_ADDRESS_H_
#define SOLIBRE_SPREADSHEET_CORE_ADDRESS_H_

#include <optional>
#include <string>
#include <string_view>

// Plain data: its members are its interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
namespace solibre::spreadsheet {

inline constexpr int kRows = 1000;
inline constexpr int kColumns = 26;
inline constexpr int kCells = kRows * kColumns;

/// A cell, zero-based: row 0 is `1`, column 0 is `A`.
struct Address {
  int row = 0;
  int column = 0;
  friend bool operator==(const Address &, const Address &) = default;

  /// The cell's place among all, row by row.
  [[nodiscard]] constexpr int Index() const { return row * kColumns + column; }
};

[[nodiscard]] constexpr Address AddressOfIndex(int index) {
  return {.row = index / kColumns, .column = index % kColumns};
}

/// `B7` as an address, letters in either case; none when it is outside the
/// sheet, `A00` included, or isn't an address (one letter, then digits,
/// nothing else). Leading zeros of the row are allowed: `A01` is `A1`.
[[nodiscard]] std::optional<Address> ParseAddress(std::string_view text);

/// `B7` for an address.
[[nodiscard]] std::string AddressText(Address address);

}  // namespace solibre::spreadsheet
// NOLINTEND(misc-non-private-member-variables-in-classes)

#endif  // SOLIBRE_SPREADSHEET_CORE_ADDRESS_H_
