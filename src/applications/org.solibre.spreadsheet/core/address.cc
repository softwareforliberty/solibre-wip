#include "address.h"

#include <optional>
#include <string>
#include <string_view>

namespace solibre::spreadsheet {

namespace {

constexpr int kLettersInAlphabet = 26;
constexpr int kDecimal = 10;

// The column of a letter in either case, or -1.
int ColumnOfLetter(char letter) {
  const int upper =
      letter >= 'a' && letter <= 'z' ? letter - 'a' + 'A' : letter;
  return upper >= 'A' && upper < 'A' + kColumns ? upper - 'A' : -1;
}

// The row a run of digits names, one-based, or 0 when it is none or past the
// sheet.
int RowOfDigits(std::string_view digits) {
  int row = 0;
  for (const char c : digits) {
    if (c < '0' || c > '9') {
      return 0;
    }
    row = row * kDecimal + (c - '0');
    if (row > kRows) {
      return 0;
    }
  }
  return row;
}

}  // namespace

std::optional<Address> ParseAddress(std::string_view text) {
  if (text.size() < 2) {
    return std::nullopt;
  }
  const int column = ColumnOfLetter(text[0]);
  const int row = RowOfDigits(text.substr(1));
  if (column < 0 || row < 1) {
    return std::nullopt;
  }
  return Address{.row = row - 1, .column = column};
}

std::string AddressText(Address address) {
  static_assert(kColumns <= kLettersInAlphabet);
  return std::string(1, static_cast<char>('A' + address.column)) +
         std::to_string(address.row + 1);
}

}  // namespace solibre::spreadsheet
