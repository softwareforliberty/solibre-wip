#include <solibre/file-operations/entry_names.h>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace solibre::fileoperations {

namespace {

// The numbers tried before a name taken for ever gives up: far more than a
// folder of Files' cap holds.
constexpr std::size_t kMostNumber = 100000;

// The mask and value of a UTF-8 continuation byte, 10xxxxxx.
constexpr unsigned char kContinuationMask = 0xC0;
constexpr unsigned char kContinuation = 0x80;

// `text` cut to at most `limit` bytes, at a character boundary.
std::string Cut(const std::string &text, std::size_t limit) {
  if (text.size() <= limit) {
    return text;
  }
  std::size_t end = limit;
  while (end > 0 && (static_cast<unsigned char>(text[end]) &
                     kContinuationMask) == kContinuation) {
    --end;
  }
  return text.substr(0, end);
}

// The extension of a document's name: from its last `.`, unless that is its
// first byte. A folder has none.
std::string ExtensionOf(const std::string &name, bool folder) {
  const std::size_t dot = name.rfind('.');
  if (folder || dot == std::string::npos || dot == 0) {
    return "";
  }
  return name.substr(dot);
}

// The text after the base name: a space and the number from 2, or nothing.
std::string NumberText(std::size_t number) {
  return number == 1 ? "" : " " + std::to_string(number);
}

}  // namespace

std::optional<NameRule> ShapeRule(std::string_view name) {
  if (name.empty()) {
    return NameRule::kEmpty;
  }
  if (name.contains('/')) {
    return NameRule::kSlash;
  }
  if (name == "." || name == "..") {
    return NameRule::kDot;
  }
  if (name.size() > kMostNameBytes) {
    return NameRule::kTooLong;
  }
  return std::nullopt;
}

std::string NumberedName(const std::string &name, bool folder,
                         std::string_view added, std::size_t most_bytes,
                         const NameTaken &taken) {
  const std::string kept_extension = ExtensionOf(name, folder);
  std::string candidate;
  for (std::size_t number = 1; number <= kMostNumber; ++number) {
    const std::string numbered = NumberText(number);
    // An extension too long to leave room for the number, and one stem byte,
    // is cut with the name. Either way the fixed parts and `added` are far
    // less than `most_bytes`, which is at least `kMostTrashNameBytes`, so the
    // room left for the stem never wraps.
    const bool fits =
        kept_extension.size() + numbered.size() + added.size() < most_bytes;
    const std::string extension = fits ? kept_extension : "";
    const std::string base = name.substr(0, name.size() - extension.size());
    const std::size_t stem_room =
        most_bytes - extension.size() - numbered.size() - added.size();
    candidate = Cut(base, stem_room);
    candidate += added;
    candidate += numbered;
    candidate += extension;
    if (!taken(candidate)) {
      break;
    }
  }
  return candidate;
}

std::string TrashName(const std::string &name, bool folder,
                      const NameTaken &taken) {
  return NumberedName(name, folder, "", kMostTrashNameBytes, taken);
}

}  // namespace solibre::fileoperations
