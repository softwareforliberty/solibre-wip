// The format of a document by its path, and the set of formats a manifest's
// `opens` lists (spreadsheet R31): what the core asks to pick the app that
// opens a document. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_DOCUMENT_FORMAT_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_DOCUMENT_FORMAT_H_

#include <cstdint>
#include <string_view>

namespace solibre::display {

/// A format of document an app can open.
enum class DocumentFormat : std::uint8_t {
  kText,
  kCsv,
};

/// A set of document formats, each held once.
class DocumentFormats {
 public:
  /// Adds `format`, and says whether it was not in the set already.
  constexpr bool Add(DocumentFormat format) {
    const std::uint8_t bit = Bit(format);
    const bool added = (bits_ & bit) == 0;
    bits_ = static_cast<std::uint8_t>(bits_ | bit);
    return added;
  }

  [[nodiscard]] constexpr bool Has(DocumentFormat format) const {
    return (bits_ & Bit(format)) != 0;
  }

  [[nodiscard]] constexpr bool Empty() const { return bits_ == 0; }

  friend constexpr bool operator==(const DocumentFormats &,
                                   const DocumentFormats &) = default;

 private:
  static constexpr std::uint8_t Bit(DocumentFormat format) {
    return static_cast<std::uint8_t>(1U << static_cast<std::uint8_t>(format));
  }

  std::uint8_t bits_ = 0;
};

/// `kCsv` when the path's last segment ends in `.csv`, in any case, else
/// `kText`.
[[nodiscard]] DocumentFormat FormatOf(std::string_view path);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_DOCUMENT_FORMAT_H_
