// A libFuzzer harness over the file Text Editor reads (text-editor Q2, R22,
// R23; adoption R21): any bytes of at most 64 KiB are refused by the toolkit's
// `IsText` and stay as they were, or are text that is read in place with no CR
// and no NUL, the file's ending that of its first line break, and that writes
// back, whole or in chunks cut anywhere, to bytes that read as the same text
// and ending.
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <solibre/app-framework/document_files.h>

#include "core/document_text.h"

namespace {

namespace editor = solibre::texteditor;

// The most bytes of a file the harness reads.
constexpr std::size_t kMostBytes = std::size_t{64} * 1024;

// Ends the run when `holds` doesn't.
void Require(bool holds) {
  if (!holds) {
    std::abort();
  }
}

// `text` written in chunks of `step` bytes with `ending`.
std::string EncodedInChunks(const editor::Encoder &encoder,
                            std::string_view text, std::size_t step) {
  std::string written;
  for (std::size_t at = 0; at < text.size(); at += step) {
    written += encoder.Encode(text.substr(at, step));
  }
  return written;
}

// What reading `written` gives must be `text` with `ending`.
void RequireReadsAs(const std::string &written, std::string_view text,
                    editor::Ending ending) {
  std::vector<char> again(written.begin(), written.end());
  Require(solibre::appframework::IsText(again));
  const editor::Decoded decoded = editor::Decode(again);
  Require(std::string_view(again.data(), decoded.size) == text);
  // A text with no line break has the ending LF, whatever was asked.
  Require(text.find('\n') == std::string_view::npos
              ? decoded.ending == editor::Ending::kLf
              : decoded.ending == ending);
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data,
                                      std::size_t size) {
  if (size > kMostBytes) {
    return 0;
  }
  // The bytes are a file's, which `Decode` reads as chars.
  std::vector<char> bytes;
  bytes.reserve(size);
  for (const std::uint8_t byte : std::span(data, size)) {
    bytes.push_back(static_cast<char>(byte));
  }
  const std::vector<char> before = bytes;
  // The shell's read: `IsText` first, then `Decode` of what it accepted.
  if (!solibre::appframework::IsText(bytes)) {
    Require(bytes == before);
    return 0;
  }
  const editor::Decoded decoded = editor::Decode(bytes);
  Require(decoded.size <= size);
  const std::string_view text(bytes.data(), decoded.size);
  Require(text.find('\r') == std::string_view::npos);
  Require(text.find('\0') == std::string_view::npos);

  const editor::Encoder encoder(decoded.ending);
  const std::string whole = encoder.Encode(text);
  RequireReadsAs(whole, text, decoded.ending);
  // A chunk may end anywhere, between a CR and its LF included.
  const std::size_t step = size % 7 + 1;
  Require(EncodedInChunks(encoder, text, step) == whole);
  return 0;
}
