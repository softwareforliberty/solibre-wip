#include "document_text.h"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace solibre::texteditor {

namespace {

constexpr char kLf = '\n';
constexpr char kCr = '\r';

// The ending a first line break gives: `byte` is its first byte, and `crlf`
// says it is a CR followed by an LF.
Ending EndingOf(char byte, bool crlf) {
  if (byte == kLf) {
    return Ending::kLf;
  }
  return crlf ? Ending::kCrLf : Ending::kCr;
}

}  // namespace

std::string_view EndingName(Ending ending) {
  switch (ending) {
    case Ending::kLf:
      return "LF";
    case Ending::kCrLf:
      return "CRLF";
    case Ending::kCr:
      return "CR";
  }
  return {};
}

Decoded Decode(std::span<char> bytes) {
  Decoded decoded;
  bool first_break = true;
  std::size_t written = 0;
  for (std::size_t read = 0; read < bytes.size(); ++read) {
    char byte = bytes[read];
    if (byte == kCr || byte == kLf) {
      const bool crlf =
          byte == kCr && read + 1 < bytes.size() && bytes[read + 1] == kLf;
      if (first_break) {
        first_break = false;
        decoded.ending = EndingOf(byte, crlf);
      }
      read += crlf ? 1 : 0;
      byte = kLf;
    }
    bytes[written++] = byte;
  }
  decoded.size = written;
  return decoded;
}

std::string Encoder::Encode(std::string_view chunk) const {
  if (ending_ == Ending::kLf) {
    return std::string(chunk);
  }
  const std::string_view ending = ending_ == Ending::kCrLf ? "\r\n" : "\r";
  std::string encoded;
  encoded.reserve(chunk.size());
  for (const char byte : chunk) {
    if (byte == kLf) {
      encoded += ending;
    } else {
      encoded += byte;
    }
  }
  return encoded;
}

}  // namespace solibre::texteditor
