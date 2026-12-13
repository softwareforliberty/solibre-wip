// The worker's port to Unicode text analysis (toolkit-demo R16 to R19): line
// breaks, graphemes, words, bidirectional levels and scripts, all by byte
// offset into UTF-8. Pure; `sys/unicode` implements it over libunibreak and
// SheenBidi, and the tests fake it.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_UNICODE_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_UNICODE_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

namespace solibre::display {

/// Whether a line may break after a byte of the text (UAX #14).
enum class LineBreak : std::uint8_t {
  /// Inside a character, or no break is possible after it.
  kNone,
  kAllowed,
  kMandatory,
};

/// A segment of UAX #29's word boundaries: the bytes `[begin, end)`.
struct Segment {
  std::size_t begin = 0;
  std::size_t end = 0;
  /// It holds a letter or a digit (General Category L or N).
  bool word = false;
};

/// The base direction of a paragraph: that of its first strong character, or
/// one the caller fixes (the worker asks for the first, the tests for all
/// three).
enum class BaseDirection : std::uint8_t { kAuto, kLeftToRight, kRightToLeft };

/// One paragraph's resolved bidirectional levels (UAX #9).
struct BidiParagraph {
  /// 0 for a left-to-right paragraph, 1 for a right-to-left one.
  std::uint8_t base_level = 0;
  /// The embedding level of each byte, before a line applies UAX #9's L1.
  std::vector<std::uint8_t> levels;
  /// What the implementation keeps to order lines of the paragraph. Null for a
  /// paragraph with no text, or one the implementation could not analyse: it
  /// has no runs.
  std::shared_ptr<const void> state;
};

/// A run of bytes at one level, in the order a line shows them.
struct VisualRun {
  std::size_t begin = 0;
  std::size_t end = 0;
  std::uint8_t level = 0;
};

/// An ISO 15924 tag, four letters packed as HarfBuzz packs them (the first
/// letter in the high byte), so `hb_script_from_iso15924_tag` takes it. Zero
/// is no script: a byte the implementation could not analyse.
using ScriptTag = std::uint32_t;

class UnicodeText {
 public:
  UnicodeText() = default;
  UnicodeText(const UnicodeText &) = delete;
  UnicodeText &operator=(const UnicodeText &) = delete;
  UnicodeText(UnicodeText &&) = delete;
  UnicodeText &operator=(UnicodeText &&) = delete;
  virtual ~UnicodeText() = default;

  /// For each byte, whether a line may break after it. The last byte is
  /// always `kMandatory`.
  [[nodiscard]] virtual std::vector<LineBreak> LineBreaks(
      std::string_view text) = 0;

  /// `text.size() + 1` flags: whether a grapheme cluster starts at each byte
  /// offset, the end included.
  [[nodiscard]] virtual std::vector<bool> Graphemes(std::string_view text) = 0;

  /// The word segments, in order, covering the text.
  [[nodiscard]] virtual std::vector<Segment> Words(std::string_view text) = 0;

  /// The levels of one paragraph in the base direction asked for. A text that
  /// holds a paragraph separator is analysed to its first one.
  [[nodiscard]] virtual BidiParagraph Bidi(std::string_view paragraph,
                                           BaseDirection direction) = 0;

  /// The runs of the line `[begin, end)` of the paragraph in visual order,
  /// with UAX #9's L1 (trailing white space) and L2 applied; none when the
  /// line lies outside the paragraph.
  [[nodiscard]] virtual std::vector<VisualRun> Reorder(
      const BidiParagraph &paragraph, std::size_t begin, std::size_t end) = 0;

  /// The script of each byte, common and inherited characters resolved to the
  /// script they sit in.
  [[nodiscard]] virtual std::vector<ScriptTag> Scripts(
      std::string_view text) = 0;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_UNICODE_H_
