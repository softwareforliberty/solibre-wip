#include "listing.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "files_ports.h"

namespace solibre::files {

namespace {

constexpr std::uint64_t kThousand = 1000;
// The tenths of a unit that read 1000.0, which a size of the unit below says
// instead as 1.0 of the next.
constexpr std::uint64_t kTenth = 10;
constexpr std::uint64_t kThousandUnits = kTenth * kThousand;

// A name over this many bytes is cut to fit a title, within kCutBytes and then
// the three bytes of `…`.
constexpr std::size_t kMostNameBytes = 128;
constexpr std::size_t kCutBytes = 125;
constexpr std::string_view kEllipsis = "\xE2\x80\xA6";
constexpr std::string_view kReplacement = "\xEF\xBF\xBD";
constexpr std::string_view kDash = "\xE2\x80\x94";
constexpr std::string_view kMore = "More items not shown";

// UTF-8's lead and continuation bytes.
constexpr unsigned kContinuationMask = 0xC0;
constexpr unsigned kContinuation = 0x80;
constexpr unsigned kContinuationBits = 0x3F;
constexpr unsigned kContinuationWidth = 6;
// The bits of a lead byte that belong to the code point.
constexpr unsigned kTwoByteBits = 0x1F;
constexpr unsigned kThreeByteBits = 0x0F;
constexpr unsigned kFourByteBits = 0x07;
constexpr unsigned kLargestAscii = 0x7F;
constexpr std::uint32_t kLargestPoint = 0x10FFFF;
constexpr std::uint32_t kFirstSurrogate = 0xD800;
constexpr std::uint32_t kLastSurrogate = 0xDFFF;

/// How a lead byte starts a sequence: its length and the bits it holds.
struct Lead {
  std::size_t length;
  unsigned bits;
  std::uint32_t lowest;  // the smallest point that needs this many bytes
};

// The lead of a sequence of two to four bytes, or a length of 0 for a byte
// that starts none (a continuation, or C0, C1 and F5 to FF).
Lead LeadOf(unsigned byte) {
  constexpr unsigned kTwoFrom = 0xC2;
  constexpr unsigned kThreeFrom = 0xE0;
  constexpr unsigned kFourFrom = 0xF0;
  constexpr unsigned kFourTo = 0xF4;
  constexpr std::uint32_t kThreeLowest = 0x800;
  constexpr std::uint32_t kFourLowest = 0x10000;
  if (byte < kTwoFrom) {
    return {0, 0, 0};
  }
  if (byte < kThreeFrom) {
    return {2, byte & kTwoByteBits, 0};
  }
  if (byte < kFourFrom) {
    return {3, byte & kThreeByteBits, kThreeLowest};
  }
  if (byte <= kFourTo) {
    return {4, byte & kFourByteBits, kFourLowest};
  }
  return {0, 0, 0};
}

// The length of the valid sequence that starts at `at` in `text`, or 0.
std::size_t ValidLength(std::string_view text, std::size_t at) {
  const unsigned first = static_cast<unsigned char>(text[at]);
  if (first <= kLargestAscii) {
    return 1;
  }
  const Lead lead = LeadOf(first);
  if (lead.length == 0 || at + lead.length > text.size()) {
    return 0;
  }
  std::uint32_t point = lead.bits;
  for (std::size_t each = 1; each < lead.length; ++each) {
    const unsigned next = static_cast<unsigned char>(text[at + each]);
    if ((next & kContinuationMask) != kContinuation) {
      return 0;
    }
    point = (point << kContinuationWidth) | (next & kContinuationBits);
  }
  const bool overlong = point < lead.lowest;
  const bool surrogate = point >= kFirstSurrogate && point <= kLastSurrogate;
  return overlong || surrogate || point > kLargestPoint ? 0 : lead.length;
}

bool IsContinuation(char byte) {
  return (static_cast<unsigned char>(byte) & kContinuationMask) ==
         kContinuation;
}

std::string KindText(Kind kind) {
  switch (kind) {
    case Kind::kFolder:
      return "Folder";
    case Kind::kDocument:
      return "Document";
    case Kind::kLink:
      return "Link";
    case Kind::kOther:
      break;
  }
  return "Other";
}

// The tenths of `unit` that `bytes` is, rounded half up.
std::uint64_t Tenths(std::uint64_t bytes, std::uint64_t unit) {
  const std::uint64_t tenth = unit / kTenth;
  return (bytes / tenth) + (bytes % tenth >= tenth / 2 ? 1 : 0);
}

std::string TenthsText(std::uint64_t tenths, std::string_view unit) {
  return std::to_string(tenths / kTenth) + "." +
         std::to_string(tenths % kTenth) + " " + std::string(unit);
}

// An entry with its name lowered once, which every comparison of the sort then
// reads.
struct Keyed {
  std::string key;
  Entry entry;
};

std::string Lowered(std::string_view text) {
  std::string lowered(text);
  for (char &each : lowered) {
    if (each >= 'A' && each <= 'Z') {
      each = static_cast<char>(each - 'A' + 'a');
    }
  }
  return lowered;
}

bool Before(const Keyed &a, const Keyed &b) {
  const bool a_folder = a.entry.kind == Kind::kFolder;
  const bool b_folder = b.entry.kind == Kind::kFolder;
  if (a_folder != b_folder) {
    return a_folder;
  }
  return a.key != b.key ? a.key < b.key : a.entry.name < b.entry.name;
}

Row RowOf(Entry entry) {
  const bool sized = entry.kind == Kind::kDocument;
  Row row;
  row.shown = Printable(entry.name);
  row.kind_text = KindText(entry.kind);
  row.size_text = sized ? SizeText(entry.size) : std::string(kDash);
  row.kind = entry.kind;
  row.name = std::move(entry.name);
  return row;
}

}  // namespace

Listing::Listing(std::vector<Entry> entries) {
  const bool more = entries.size() > kMostEntries;
  if (more) {
    entries.resize(kMostEntries);
  }
  std::vector<Keyed> keyed;
  keyed.reserve(entries.size());
  for (Entry &entry : entries) {
    if (!entry.name.empty() && entry.name.front() != '.') {
      keyed.push_back({Lowered(entry.name), std::move(entry)});
    }
  }
  std::ranges::sort(keyed, Before);
  rows_.reserve(keyed.size() + 1);
  for (Keyed &each : keyed) {
    rows_.push_back(RowOf(std::move(each.entry)));
  }
  if (more) {
    Row row;
    row.name = std::string(kMore);
    row.shown = row.name;
    row.more = true;
    rows_.push_back(std::move(row));
  }
}

std::string SizeText(std::uint64_t bytes) {
  if (bytes < kThousand) {
    return bytes == 1 ? "1 byte" : std::to_string(bytes) + " bytes";
  }
  constexpr std::array<std::string_view, 3> kUnits{"KB", "MB", "GB"};
  std::uint64_t unit = kThousand;
  for (const std::string_view name : kUnits) {
    const std::uint64_t tenths = Tenths(bytes, unit);
    if (tenths < kThousandUnits) {
      return TenthsText(tenths, name);
    }
    unit *= kThousand;
  }
  return TenthsText(Tenths(bytes, unit), "TB");
}

std::string Printable(std::string_view name) {
  std::string printable;
  printable.reserve(name.size());
  std::size_t at = 0;
  while (at < name.size()) {
    const std::size_t length = ValidLength(name, at);
    if (length == 0) {
      printable += kReplacement;
      ++at;
    } else {
      printable.append(name.substr(at, length));
      at += length;
    }
  }
  return printable;
}

std::string DisplayName(std::string_view name) {
  std::string shown = Printable(name);
  if (shown.size() <= kMostNameBytes) {
    return shown;
  }
  // Back to the start of the character that the byte after the cut is in.
  std::size_t cut = kCutBytes;
  while (IsContinuation(shown[cut])) {
    --cut;
  }
  shown.resize(cut);
  shown += kEllipsis;
  return shown;
}

}  // namespace solibre::files
