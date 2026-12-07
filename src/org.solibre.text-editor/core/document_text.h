// A document's text and a file's bytes (text-editor R22, R23): reading the
// bytes in place as UTF-8 text with every line break as U+000A, and writing the
// text back with the file's own ending, a chunk at a time. Pure.
#ifndef SOLIBRE_TEXT_EDITOR_CORE_DOCUMENT_TEXT_H_
#define SOLIBRE_TEXT_EDITOR_CORE_DOCUMENT_TEXT_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>

namespace solibre::texteditor {

/// A file's line ending: CR LF when its first line break is CR LF, CR when
/// it is a lone CR, else LF (R23).
enum class Ending : std::uint8_t { kLf, kCrLf, kCr };

/// A file read as text: its first `size` bytes are the text, and `ending` is
/// the file's.
struct Decoded {
  std::size_t size = 0;
  Ending ending = Ending::kLf;
};

/// The bytes of a file that isn't UTF-8 text: they aren't valid UTF-8, or they
/// hold a NUL.
struct NotText {};

/// Reads `bytes` as text, in place: each CR LF pair and each lone CR becomes
/// one U+000A, moving the rest down, so the text is the first `Decoded::size`
/// bytes, and the ending is that of the first line break (LF when there is
/// none). Nothing is copied. `bytes` is unchanged when it isn't text.
[[nodiscard]] std::expected<Decoded, NotText> Decode(std::span<char> bytes);

/// Writes a document's text with its file's ending, a chunk at a time.
class Encoder {
 public:
  explicit Encoder(Ending ending) : ending_(ending) {}

  /// `chunk` with each U+000A as the ending. A chunk may end anywhere: no
  /// line break depends on its neighbour.
  [[nodiscard]] std::string Encode(std::string_view chunk) const;

 private:
  Ending ending_;
};

}  // namespace solibre::texteditor

#endif  // SOLIBRE_TEXT_EDITOR_CORE_DOCUMENT_TEXT_H_
