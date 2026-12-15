#include "shown.h"

#include <algorithm>
#include <cstddef>
#include <string_view>

#include "number_syntax.h"
#include "value.h"

// Indices are in range by construction, and the tests run the bounds.
// NOLINTBEGIN(cppcoreguidelines-pro-bounds-constant-array-index)
namespace solibre::spreadsheet {

namespace {

constexpr unsigned char kContinuationMask = 0xC0;
constexpr unsigned char kContinuation = 0x80;

bool IsContinuation(char byte) {
  return (static_cast<unsigned char>(byte) & kContinuationMask) ==
         kContinuation;
}

// How far a copy of `text` got, in both.
struct Copied {
  std::size_t size = 0;
  std::size_t at = 0;
};

// Copies `text` into `shown`'s buffer, each line break as a space, up to the
// buffer's size.
Copied CopyLines(std::string_view text, Shown &shown) {
  Copied copied;
  while (copied.at < text.size() && copied.size < shown.buffer.size()) {
    char c = text[copied.at++];
    if (c == '\r' || c == '\n') {
      if (c == '\r' && copied.at < text.size() && text[copied.at] == '\n') {
        ++copied.at;
      }
      c = ' ';
    }
    shown.buffer[copied.size++] = c;
  }
  return copied;
}

// How many bytes of the copy stay: when the next byte left out continues a
// character, the copy cut one, and the part that was copied goes.
std::size_t WholeCharacters(std::string_view text, const Shown &shown,
                            const Copied &copied) {
  std::size_t size = copied.size;
  if (copied.at < text.size() && IsContinuation(text[copied.at])) {
    while (size > 0 && IsContinuation(shown.buffer[size - 1])) {
      --size;
    }
    if (size > 0) {
      --size;  // the character's first byte
    }
  }
  return size;
}

void CopyText(std::string_view text, Shown &shown) {
  const Copied copied = CopyLines(text, shown);
  shown.size = WholeCharacters(text, shown, copied);
}

}  // namespace

Shown ShownOf(const Value &value) {
  Shown shown;
  switch (value.kind) {
    case ValueKind::kEmpty:
      break;
    case ValueKind::kNumber: {
      DigitBuffer digits;
      const std::string_view number = NumberDigits(value.number, digits);
      std::ranges::copy(number, shown.buffer.begin());
      shown.size = number.size();
      shown.kind = ShownKind::kNumber;
      break;
    }
    case ValueKind::kText:
      CopyText(value.text, shown);
      break;
    case ValueKind::kError: {
      const std::string_view code = ErrorText(value.error);
      std::ranges::copy(code, shown.buffer.begin());
      shown.size = code.size();
      break;
    }
  }
  return shown;
}

}  // namespace solibre::spreadsheet
// NOLINTEND(cppcoreguidelines-pro-bounds-constant-array-index)
