// What a cell shows (spreadsheet R14), built in a fixed buffer so that
// showing a cell allocates nothing (ADR 0019). Pure.
#ifndef SOLIBRE_SPREADSHEET_CORE_SHOWN_H_
#define SOLIBRE_SPREADSHEET_CORE_SHOWN_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "value.h"

// Plain data: its members are its interface. Accessors are named as a plain
// struct's would be.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,readability-identifier-naming)
namespace solibre::spreadsheet {

/// How a cell's shown text is aligned.
enum class ShownKind : std::uint8_t {
  kStart,   // text and errors, at the start
  kEnd,     // at the end
  kNumber,  // a number, at the end, fitted to the cell (R15)
};

/// The most bytes of a cell's shown text (Limits).
inline constexpr std::size_t kMostShownBytes = 256;

/// A cell's shown text and its kind; it holds its own text.
struct Shown {
  std::array<char, kMostShownBytes> buffer{};
  std::size_t size = 0;
  ShownKind kind = ShownKind::kStart;

  /// The text, alive as long as this is.
  [[nodiscard]] std::string_view text() const { return {buffer.data(), size}; }
};

/// What `value` shows: nothing for an empty one; a text as it is, each line
/// break (CR LF, a lone CR or a lone LF) as one space, cut on a character
/// boundary at 256 bytes; a number as its shortest digits; an error's code.
[[nodiscard]] Shown ShownOf(const Value &value);

}  // namespace solibre::spreadsheet
// NOLINTEND(misc-non-private-member-variables-in-classes,readability-identifier-naming)

#endif  // SOLIBRE_SPREADSHEET_CORE_SHOWN_H_
