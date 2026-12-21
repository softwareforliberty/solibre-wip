// The texts of an entry that every caller shows the same way (files-app R25,
// R27, Kinds; file-libraries R1, R16): the dash and the ellipsis, an entry's
// kind and its text, the count of a folder's entries, sizes, dates and names
// as they are shown. Pure.
#ifndef SOLIBRE_FILE_OPERATIONS_ENTRY_TEXTS_H_
#define SOLIBRE_FILE_OPERATIONS_ENTRY_TEXTS_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <string_view>

#include <solibre/file-operations/ports.h>

namespace solibre::fileoperations {

/// The `…` that cuts a name or leaves out crumbs, and the `—` of a size, a
/// date or a count that can't be read.
inline constexpr std::string_view kEllipsis = "\xE2\x80\xA6";
inline constexpr std::string_view kDash = "\xE2\x80\x94";

/// The folder of the home folder that is hidden whatever its name.
inline constexpr std::string_view kHiddenHomeFolder = "library";

/// What an entry is for its kind text and its icon: its kind, and for a
/// document the kind its extension gives it (Kinds).
enum class EntryKind : std::uint8_t {
  kFolder,
  kDocument,
  kLink,
  kOther,
  kText,
  kImage,
  kPdf,
  kAudio,
  kVideo,
  kArchive
};

/// The kind of `entry`: a folder, a link or another kind as it is, a document
/// by its extension compared without case, else a plain document.
[[nodiscard]] EntryKind EntryKindOf(const Entry &entry);

/// The text of a kind: `Folder`, `Document`, `Link`, `Other`, `Text`, `Image`,
/// `PDF`, `Audio`, `Video` or `Archive`.
[[nodiscard]] std::string KindText(EntryKind kind);

/// A folder's entry count as the folder list and Properties show it: `1 item`,
/// `<n> items`, `10,000+ items` over the cap, or `—` when it can't be read
/// (files-app R27). The one count text (R16).
[[nodiscard]] std::string CountText(
    const std::expected<std::size_t, int> &count);

/// A size as it is written: `<n> bytes` (`1 byte`), or one decimal, rounded
/// half up, of the first of KB, MB, GB and TB (powers of 1,000) that keeps it
/// below `1000.0`, or of TB.
[[nodiscard]] std::string SizeText(std::uint64_t bytes);

/// A time of day, seconds since the epoch, as `YYYY-MM-DD HH:MM` in UTC.
[[nodiscard]] std::string DateText(std::int64_t seconds);

/// As `DateText`, with the seconds and the zone: `2026-12-14 09:30:05 UTC`.
[[nodiscard]] std::string LongDateText(std::int64_t seconds);

/// `name` as valid UTF-8: each byte that isn't part of a valid sequence is
/// U+FFFD.
[[nodiscard]] std::string Printable(std::string_view name);

/// `name` as a title or a toolbar shows it: `Printable`, then, when that is
/// over 128 bytes, cut at the last character boundary within 125 bytes and
/// ended with `…`.
[[nodiscard]] std::string DisplayName(std::string_view name);

/// `text` with its ASCII letters lowered, which is how the search and the
/// filter compare.
[[nodiscard]] std::string Lowered(std::string_view text);

}  // namespace solibre::fileoperations

#endif  // SOLIBRE_FILE_OPERATIONS_ENTRY_TEXTS_H_
