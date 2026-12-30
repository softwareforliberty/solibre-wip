#include "list_keys.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/toolkit/types.h>

#include "ports.h"

namespace solibre::toolkit::detail {

namespace {

// jscpd:ignore-start (Files' own copy of these goes with its list keys)
// The keysyms of xkb that move a list.
constexpr std::uint32_t kHome = 0xff50;
constexpr std::uint32_t kPageUp = 0xff55;
constexpr std::uint32_t kPageDown = 0xff56;
constexpr std::uint32_t kEnd = 0xff57;

// The text of a control character, such as Enter's or BackSpace's, is no text
// to search by.
constexpr unsigned char kFirstPrintable = 0x20;
constexpr unsigned char kDelete = 0x7f;

// How long a search lasts after the press that last added to it.
constexpr std::chrono::seconds kSearchLasts{1};

bool TypesText(std::string_view text) {
  return !text.empty() &&
         static_cast<unsigned char>(text.front()) >= kFirstPrintable &&
         static_cast<unsigned char>(text.front()) != kDelete;
}

// jscpd:ignore-end

// An ASCII letter in lower case; every other byte as it is.
char Lower(char byte) {
  return byte >= 'A' && byte <= 'Z' ? static_cast<char>(byte - 'A' + 'a')
                                    : byte;
}

// Whether `text` starts with `prefix`, ASCII letters compared without case.
bool StartsWith(const std::string &text, const std::string &prefix) {
  return text.size() >= prefix.size() &&
         std::equal(prefix.begin(), prefix.end(), text.begin(),
                    [](char a, char b) { return Lower(a) == Lower(b); });
}

std::uint32_t PageDown(std::optional<std::uint32_t> selected,
                       std::uint32_t rows, std::uint32_t shown) {
  if (!selected) {
    return 0;
  }
  const std::uint32_t last = rows - 1;
  return *selected >= last - std::min(last, shown) ? last : *selected + shown;
}

std::uint32_t PageUp(std::optional<std::uint32_t> selected, std::uint32_t rows,
                     std::uint32_t shown) {
  if (!selected) {
    return rows - 1;
  }
  return *selected <= shown ? 0 : *selected - shown;
}

// What one of the moving keys selects, or nothing for any other key.
std::optional<ListKeyResult> Moved(std::uint32_t keysym, std::uint32_t rows,
                                   std::optional<std::uint32_t> selected,
                                   std::uint32_t shown) {
  std::optional<std::uint32_t> row;
  switch (keysym) {
    case kHome:
      row = 0;
      break;
    case kEnd:
      row = rows - 1;
      break;
    case kPageUp:
      row = PageUp(selected, rows, shown);
      break;
    case kPageDown:
      row = PageDown(selected, rows, shown);
      break;
    default:
      return std::nullopt;
  }
  return ListKeyResult{.taken = true, .select = rows == 0 ? std::nullopt : row};
}

}  // namespace

void ListKeys::SetTypeAhead(TextOfRow text_of_row) {
  text_of_row_ = std::move(text_of_row);
  search_.clear();
  last_press_.reset();
}

std::optional<std::uint32_t> ListKeys::Search(const std::string &text,
                                              TimePoint now,
                                              std::uint32_t rows) {
  if (last_press_ && now - *last_press_ >= kSearchLasts) {
    search_.clear();
  }
  search_ += text;
  last_press_ = now;
  for (std::uint32_t row = 0; row < rows; ++row) {
    if (StartsWith(text_of_row_(row), search_)) {
      return row;
    }
  }
  return std::nullopt;
}

ListKeyResult ListKeys::Press(const Key &key, TimePoint now, std::uint32_t rows,
                              std::optional<std::uint32_t> selected,
                              std::uint32_t rows_shown) {
  if (!key.pressed || key.modifiers.HasCommand()) {
    return {};
  }
  if (const auto moved = Moved(key.keysym, rows, selected,
                               std::max<std::uint32_t>(rows_shown, 1))) {
    return *moved;
  }
  if (!text_of_row_ || !TypesText(key.text)) {
    return {};
  }
  return {.taken = true, .select = Search(key.text, now, rows)};
}

}  // namespace solibre::toolkit::detail
