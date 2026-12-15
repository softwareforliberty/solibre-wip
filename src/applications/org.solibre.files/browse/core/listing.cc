#include "listing.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <span>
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
constexpr std::string_view kReplacement = "\xEF\xBF\xBD";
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

// The kinds of a regular file by its extension, compared without case (the
// spec's Kinds table), each with the icon of the same kind.
struct FileKind {
  std::string_view text;
  std::string_view icon;
  std::span<const std::string_view> extensions;
};

constexpr std::array<std::string_view, 15> kTextExtensions{
    "txt", "md", "kdl", "csv", "log", "json", "xml", "html",
    "css", "c",  "cc",  "cpp", "h",   "py",   "sh"};
constexpr std::array<std::string_view, 7> kImageExtensions{
    "png", "jpg", "jpeg", "gif", "svg", "webp", "bmp"};
constexpr std::array<std::string_view, 1> kPdfExtensions{"pdf"};
constexpr std::array<std::string_view, 6> kAudioExtensions{
    "mp3", "ogg", "oga", "flac", "wav", "opus"};
constexpr std::array<std::string_view, 4> kVideoExtensions{"mp4", "mkv", "webm",
                                                           "mov"};
constexpr std::array<std::string_view, 7> kArchiveExtensions{
    "zip", "tar", "gz", "xz", "zst", "bz2", "7z"};

constexpr std::array<FileKind, 6> kFileKinds{{
    {"Text", "text", kTextExtensions},
    {"Image", "image", kImageExtensions},
    {"PDF", "pdf", kPdfExtensions},
    {"Audio", "audio", kAudioExtensions},
    {"Video", "video", kVideoExtensions},
    {"Archive", "archive", kArchiveExtensions},
}};

// The text after the last dot of a name that has one past its first byte,
// lowered; empty for no extension.
std::string ExtensionOf(std::string_view name) {
  const std::size_t dot = name.rfind('.');
  if (dot == std::string_view::npos || dot == 0) {
    return {};
  }
  return Lowered(name.substr(dot + 1));
}

// The kind a regular file's extension gives it, or none.
const FileKind *FileKindOf(std::string_view name) {
  const std::string extension = ExtensionOf(name);
  for (const FileKind &kind : kFileKinds) {
    if (std::ranges::find(kind.extensions, extension) !=
        kind.extensions.end()) {
      return &kind;
    }
  }
  return nullptr;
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

std::string IconOf(const Entry &entry) {
  if (entry.kind == Kind::kFolder) {
    return "folder";
  }
  if (entry.kind == Kind::kDocument) {
    if (const FileKind *kind = FileKindOf(entry.name)) {
      return std::string(kind->icon);
    }
  }
  return "document";
}

std::string KindTextOf(const Entry &entry) {
  if (entry.kind == Kind::kDocument) {
    if (const FileKind *kind = FileKindOf(entry.name)) {
      return std::string(kind->text);
    }
  }
  return KindText(entry.kind);
}

// A hidden entry: a name that starts with a dot, and in the home folder
// `library`.
bool IsHidden(const std::string &name, bool home_folder) {
  return name.front() == '.' || (home_folder && name == kHiddenHomeFolder);
}

Row RowOf(Entry entry, bool home_folder) {
  Row row;
  row.shown = Printable(entry.name);
  row.key = Lowered(entry.name);
  row.kind_text = KindTextOf(entry);
  row.icon = IconOf(entry);
  row.size_text =
      entry.kind == Kind::kDocument ? SizeText(entry.size) : std::string(kDash);
  row.modified_text =
      entry.modified ? DateText(*entry.modified) : std::string(kDash);
  row.kind = entry.kind;
  row.size = entry.size;
  row.modified = entry.modified;
  row.hidden = IsHidden(entry.name, home_folder);
  row.name = std::move(entry.name);
  return row;
}

// Whether `a` comes before `b` by name: the lowered names, then the names.
bool NameBefore(const Row &a, const Row &b) {
  return a.key != b.key ? a.key < b.key : a.name < b.name;
}

// Whether `a` comes before `b` by size when documents are by their bytes, and
// the answer is not a tie: a document before the others, then by bytes.
// `folders` is whether both are folders, whose order is by name under Size.
std::optional<bool> BySize(const Row &a, const Row &b, bool folders) {
  const bool a_document = a.kind == Kind::kDocument;
  const bool b_document = b.kind == Kind::kDocument;
  if (!folders && a_document != b_document) {
    return a_document;
  }
  if (a_document && b_document && a.size != b.size) {
    return a.size < b.size;
  }
  return std::nullopt;
}

// Whether `a` comes before `b` in `column`'s order, ties by name.
bool Before(const Row &a, const Row &b, Column column, bool folders) {
  std::optional<bool> decided;
  if (column == Column::kKind && a.kind_text != b.kind_text) {
    decided = a.kind_text < b.kind_text;
  } else if (column == Column::kSize) {
    decided = BySize(a, b, folders);
  } else if (column == Column::kModified && a.modified != b.modified) {
    decided = a.modified < b.modified;
  }
  return decided.value_or(NameBefore(a, b));
}

// The seconds in a day, and the days between 0000-03-01 and 1970-01-01, which
// the calendar below counts from.
constexpr std::int64_t kSecondsPerDay = 86400;
constexpr std::int64_t kDaysToEpoch = 719468;
constexpr std::int64_t kSecondsPerHour = 3600;
constexpr std::int64_t kSecondsPerMinute = 60;

// A date of the proleptic Gregorian calendar.
struct Date {
  std::int64_t year;
  unsigned month;
  unsigned day;
};

// The calendar date of a count of days since 1970-01-01, by the algorithm
// of Howard Hinnant's `civil_from_days`: years run from March, so that a leap
// day ends one, in eras of 400 years that repeat exactly.
Date DateOfDay(std::int64_t days) {
  constexpr std::int64_t kEra = 146097;  // days in 400 years
  constexpr std::int64_t kYear = 365;
  constexpr std::int64_t kFourYears = 1460;
  constexpr std::int64_t kHundredYears = 36524;
  constexpr std::int64_t kMonthsToDays = 153;  // days of five months
  constexpr std::int64_t kMarchToJanuary = 10;
  const std::int64_t shifted = days + kDaysToEpoch;
  const std::int64_t era =
      (shifted >= 0 ? shifted : shifted - (kEra - 1)) / kEra;
  const std::int64_t day_of_era = shifted - (era * kEra);
  const std::int64_t year_of_era =
      (day_of_era - (day_of_era / kFourYears) + (day_of_era / kHundredYears) -
       (day_of_era / (kEra - 1))) /
      kYear;
  const std::int64_t day_of_year =
      day_of_era -
      ((kYear * year_of_era) + (year_of_era / 4) - (year_of_era / 100));
  const std::int64_t month_of_year = ((5 * day_of_year) + 2) / kMonthsToDays;
  const std::int64_t day =
      day_of_year - (((kMonthsToDays * month_of_year) + 2) / 5) + 1;
  const std::int64_t month =
      month_of_year < kMarchToJanuary ? month_of_year + 3 : month_of_year - 9;
  const std::int64_t year = year_of_era + (era * 400) + (month <= 2 ? 1 : 0);
  return {year, static_cast<unsigned>(month), static_cast<unsigned>(day)};
}

// `seconds` split into the days since the epoch, and the second of that day,
// both rounded down so that a time before the epoch has a day before it.
struct Split {
  std::int64_t days;
  std::int64_t second;
};

Split SplitOf(std::int64_t seconds) {
  std::int64_t days = seconds / kSecondsPerDay;
  std::int64_t second = seconds % kSecondsPerDay;
  if (second < 0) {
    second += kSecondsPerDay;
    --days;
  }
  return {days, second};
}

std::string MinuteText(const Split &split) {
  const Date date = DateOfDay(split.days);
  return std::format("{:04}-{:02}-{:02} {:02}:{:02}", date.year, date.month,
                     date.day, split.second / kSecondsPerHour,
                     (split.second % kSecondsPerHour) / kSecondsPerMinute);
}

}  // namespace

std::string CountText(const std::expected<std::size_t, int> &count) {
  if (!count) {
    return std::string(kDash);
  }
  if (*count > kMostEntries) {
    return "10,000+ items";
  }
  return *count == 1 ? "1 item" : std::to_string(*count) + " items";
}

std::string Lowered(std::string_view text) {
  std::string lowered(text);
  for (char &each : lowered) {
    if (each >= 'A' && each <= 'Z') {
      each = static_cast<char>(each - 'A' + 'a');
    }
  }
  return lowered;
}

Listing::Listing(std::vector<Entry> entries, bool home_folder)
    : more_(entries.size() > kMostEntries) {
  if (more_) {
    entries.resize(kMostEntries);
  }
  rows_.reserve(entries.size());
  for (Entry &entry : entries) {
    if (!entry.name.empty()) {
      rows_.push_back(RowOf(std::move(entry), home_folder));
    }
  }
}

Arrangement::Arrangement(std::shared_ptr<const Listing> listing,
                         std::vector<std::size_t> order)
    : listing_(std::move(listing)), order_(std::move(order)) {
  more_row_.name = std::string(kMore);
  more_row_.shown = more_row_.name;
  more_row_.more = true;
}

const Row &Arrangement::RowAt(std::size_t at) const {
  return at < order_.size() ? listing_->Rows()[order_[at]] : more_row_;
}

Arrangement Arrange(std::shared_ptr<const Listing> listing,
                    const ViewOptions &options) {
  const std::string filter = Lowered(options.filter);
  const std::vector<Row> &rows = listing->Rows();
  // The folders and the rest, each in its own order, which a reversed sort
  // reverses apart.
  std::array<std::vector<std::size_t>, 2> parts;
  for (std::size_t at = 0; at < rows.size(); ++at) {
    const Row &row = rows[at];
    const bool left_out =
        (row.hidden && !options.hidden) ||
        (!filter.empty() && !Lowered(row.shown).contains(filter));
    if (!left_out) {
      parts.at(row.kind == Kind::kFolder ? 0 : 1).push_back(at);
    }
  }
  std::vector<std::size_t> order;
  order.reserve(parts[0].size() + parts[1].size());
  for (std::size_t part = 0; part < parts.size(); ++part) {
    std::vector<std::size_t> &indexes = parts.at(part);
    const bool folders = part == 0;
    std::ranges::sort(indexes, [&](std::size_t a, std::size_t b) {
      return Before(rows[a], rows[b], options.column, folders);
    });
    if (options.descending) {
      std::ranges::reverse(indexes);
    }
    order.insert(order.end(), indexes.begin(), indexes.end());
  }
  return {std::move(listing), std::move(order)};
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

std::string DateText(std::int64_t seconds) {
  return MinuteText(SplitOf(seconds));
}

std::string LongDateText(std::int64_t seconds) {
  const Split split = SplitOf(seconds);
  return std::format("{}:{:02} UTC", MinuteText(split),
                     split.second % kSecondsPerMinute);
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
