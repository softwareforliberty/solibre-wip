#include "lexer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <kdl.h>

#include "code_points.h"
#include "utf8.h"

namespace solibre::kdl {

namespace {

constexpr char32_t kAscii = 0x80;
constexpr char32_t kLargestCodePoint = 0x10ffff;
constexpr char32_t kSurrogateFirst = 0xd800;
constexpr char32_t kSurrogateLast = 0xdfff;
constexpr std::size_t kMaxEscapeDigits = 6;
constexpr int kHex = 16;
constexpr int kOctal = 8;
constexpr int kBinary = 2;
constexpr int kLetterOffset = 10;

// LF, VT, FF, CR, NEL, LS and PS.
constexpr std::array<CodePoints, 3> kNewlines = {
    {{.first = 0xa, .last = 0xd},
     {.first = 0x85, .last = 0x85},
     {.first = 0x2028, .last = 0x2029}}};

// The Unicode white space that is not a line end.
constexpr std::array<CodePoints, 8> kSpaces = {
    {{.first = 0x9, .last = 0x9},
     {.first = 0x20, .last = 0x20},
     {.first = 0xa0, .last = 0xa0},
     {.first = 0x1680, .last = 0x1680},
     {.first = 0x2000, .last = 0x200a},
     {.first = 0x202f, .last = 0x202f},
     {.first = 0x205f, .last = 0x205f},
     {.first = 0x3000, .last = 0x3000}}};

// The control characters but the line ends and tab; the rest that is
// disallowed is `kDisallowedAboveControls`.
constexpr std::array<CodePoints, 2> kDisallowedControls = {
    {{.first = 0x0, .last = 0x8}, {.first = 0xe, .last = 0x1f}}};

bool IsNewline(char32_t c) { return InRanges(c, kNewlines); }

bool IsSpace(char32_t c) { return InRanges(c, kSpaces); }

bool IsDisallowed(char32_t c) {
  return InRanges(c, kDisallowedControls) ||
         InRanges(c, kDisallowedAboveControls);
}

bool IsIdentifierChar(char32_t c) {
  constexpr std::string_view kExcluded = "\\/(){};[]\"#=";
  const bool excluded = c < kAscii && kExcluded.contains(static_cast<char>(c));
  return !excluded && !IsSpace(c) && !IsNewline(c) && !IsDisallowed(c);
}

bool IsDigit(char32_t c) { return c >= U'0' && c <= U'9'; }

bool IsSign(char32_t c) { return c == U'+' || c == U'-'; }

std::unexpected<ParseError> Fail(std::size_t line, std::size_t column,
                                 std::string problem) {
  return std::unexpected(ParseError{
      .line = line, .column = column, .problem = std::move(problem)});
}

// The whole text must be UTF-8 with no disallowed code point; the lexer then
// reads it without checking again.
std::optional<ParseError> Validate(std::string_view text) {
  std::size_t pos = 0;
  std::size_t line = 1;
  std::size_t column = 1;
  if (text.starts_with("\xef\xbb\xbf")) {
    pos = 3;
  }
  while (pos < text.size()) {
    const std::optional<Decoded> decoded = DecodeAt(text, pos);
    if (!decoded) {
      return ParseError{
          .line = line, .column = column, .problem = "invalid UTF-8"};
    }
    if (IsDisallowed(decoded->code_point)) {
      return ParseError{
          .line = line, .column = column, .problem = "disallowed code point"};
    }
    pos += decoded->length;
    if (decoded->code_point == U'\r' && pos < text.size() &&
        text[pos] == '\n') {
      ++pos;
    }
    if (IsNewline(decoded->code_point)) {
      ++line;
      column = 1;
    } else {
      ++column;
    }
  }
  return std::nullopt;
}

struct NumberValue {
  double value = 0;
  bool is_integer = false;
};

std::optional<int> DigitValue(char c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + kLetterOffset;
  }
  if (c >= 'A' && c <= 'F') {
    return c - 'A' + kLetterOffset;
  }
  return std::nullopt;
}

// The digits of a 0x, 0o or 0b number: one digit first, then digits and
// underscores.
std::optional<NumberValue> ParseRadix(std::string_view digits, int base) {
  if (digits.empty()) {
    return std::nullopt;
  }
  NumberValue number{.value = 0, .is_integer = true};
  for (std::size_t i = 0; i < digits.size(); ++i) {
    if (digits[i] == '_' && i > 0) {
      continue;
    }
    const std::optional<int> digit = DigitValue(digits[i]);
    if (!digit || *digit >= base) {
      return std::nullopt;
    }
    number.value = number.value * base + *digit;
  }
  return number;
}

// Reads digit (digit | _)* from `at`, appending the digits to `out`.
bool ReadInteger(std::string_view text, std::size_t &at, std::string &out) {
  if (at >= text.size() || !IsDigit(static_cast<char32_t>(text[at]))) {
    return false;
  }
  while (at < text.size() &&
         (IsDigit(static_cast<char32_t>(text[at])) || text[at] == '_')) {
    if (text[at] != '_') {
      out += text[at];
    }
    ++at;
  }
  return true;
}

// Reads `.` and the digits after it, when the text is at a `.`. False when
// the digits are wrong.
bool ReadFraction(std::string_view text, std::size_t &at, std::string &clean,
                  bool &is_integer) {
  if (at >= text.size() || text[at] != '.') {
    return true;
  }
  ++at;
  clean += '.';
  is_integer = false;
  return ReadInteger(text, at, clean);
}

// Reads `e` or `E`, a sign and the digits after it, when the text is at an
// exponent. False when the digits are wrong.
bool ReadExponent(std::string_view text, std::size_t &at, std::string &clean,
                  bool &is_integer) {
  if (at >= text.size() || (text[at] != 'e' && text[at] != 'E')) {
    return true;
  }
  ++at;
  clean += 'e';
  is_integer = false;
  if (at < text.size() && IsSign(static_cast<char32_t>(text[at]))) {
    clean += text[at];
    ++at;
  }
  return ReadInteger(text, at, clean);
}

std::optional<NumberValue> ParseDecimal(std::string_view text) {
  std::string clean;
  std::size_t at = 0;
  bool is_integer = true;
  if (!ReadInteger(text, at, clean) ||
      !ReadFraction(text, at, clean, is_integer) ||
      !ReadExponent(text, at, clean, is_integer) || at != text.size()) {
    return std::nullopt;
  }
  return NumberValue{.value = std::strtod(clean.c_str(), nullptr),
                     .is_integer = is_integer};
}

std::optional<NumberValue> ParseNumber(std::string_view word) {
  const bool negative = !word.empty() && word.front() == '-';
  if (!word.empty() && IsSign(static_cast<char32_t>(word.front()))) {
    word.remove_prefix(1);
  }
  std::optional<NumberValue> number;
  if (word.starts_with("0x")) {
    number = ParseRadix(word.substr(2), kHex);
  } else if (word.starts_with("0o")) {
    number = ParseRadix(word.substr(2), kOctal);
  } else if (word.starts_with("0b")) {
    number = ParseRadix(word.substr(2), kBinary);
  } else {
    number = ParseDecimal(word);
  }
  if (number && negative) {
    number->value = -number->value;
  }
  return number;
}

// A word that starts like a number: a digit, a sign and a digit, or a dot and
// a digit with or without a sign before it.
bool LooksLikeNumber(std::string_view word) {
  if (word.empty()) {
    return false;
  }
  std::size_t at = IsSign(static_cast<char32_t>(word.front())) ? 1 : 0;
  if (at < word.size() && word[at] == '.') {
    ++at;
  }
  return at < word.size() && IsDigit(static_cast<char32_t>(word[at]));
}

bool IsKeywordWord(std::string_view word) {
  constexpr std::array<std::string_view, 6> kWords = {"true", "false", "null",
                                                      "inf",  "-inf",  "nan"};
  return std::ranges::find(kWords, word) != kWords.end();
}

// What a string body yields while it is read: the value, or the pieces that a
// multi-line string dedents.
enum class UnitKind {
  kText,      // Any other character, or an escape's character.
  kSpace,     // A literal space.
  kNewline,   // A literal line end, normalised.
  kWsEscape,  // A backslash and the white space after it: no value.
};

struct Unit {
  UnitKind kind = UnitKind::kText;
  std::string text;
  std::size_t line = 0;
};

// Where a token starts.
struct Place {
  std::size_t line = 1;
  std::size_t column = 1;
};

class Lexer {
 public:
  explicit Lexer(std::string_view text) : text_(text) {}

  std::expected<std::vector<Token>, ParseError> Run();

 private:
  // The code point under the cursor, or 0 at the end (0 is disallowed).
  [[nodiscard]] char32_t Current() const { return CurrentAt(0); }
  [[nodiscard]] char32_t CurrentAt(std::size_t bytes_ahead) const;
  [[nodiscard]] bool AtEnd() const { return pos_ >= text_.size(); }
  // Whether the next two code points are these two.
  [[nodiscard]] bool LookingAt(char32_t first, char32_t second) const {
    return Current() == first && CurrentAt(1) == second;
  }
  [[nodiscard]] Place Here() const {
    return Place{.line = line_, .column = column_};
  }

  // Moves past one code point, or past a CR LF pair, keeping the place.
  void Advance();
  void Advance(std::size_t code_points) {
    for (std::size_t i = 0; i < code_points; ++i) {
      Advance();
    }
  }
  // The text from `begin` to the cursor.
  [[nodiscard]] std::string_view Since(std::size_t begin) const {
    return text_.substr(begin, pos_ - begin);
  }

  void Push(TokenKind kind, Place place, std::string text = {});
  void PushSpace(Place place);

  std::optional<ParseError> LexOne();
  std::optional<ParseError> LexSpace();
  std::optional<ParseError> SkipSpaceAndComments();
  std::optional<ParseError> LexEscapedLineEnd(Place start);
  std::optional<ParseError> SkipBlockComment(Place start);
  void LexLineComment(Place start);
  std::optional<ParseError> LexSlash();
  std::optional<ParseError> LexHash();
  std::optional<ParseError> LexKeyword(Place start);
  std::optional<ParseError> LexQuoted();
  std::optional<ParseError> LexWord();
  std::optional<ParseError> LexString(Place start, std::size_t hashes,
                                      bool raw);

  // Strings.
  std::optional<ParseError> LexSingleLine(Place start, std::size_t hashes,
                                          bool raw);
  std::optional<ParseError> LexMultiLine(Place start, std::size_t hashes,
                                         bool raw);
  std::optional<ParseError> ReadEscape(Place start, std::string &value);
  std::optional<ParseError> ReadUnicodeEscape(Place at, std::string &value);
  std::optional<char32_t> ReadEscapeDigits();
  void SkipWhiteSpaceEscape();
  // Whether the cursor is at `quotes` quotes and `hashes` hashes.
  [[nodiscard]] bool AtClosing(std::size_t quotes, std::size_t hashes) const;
  void AppendCurrent(std::string &out);
  std::optional<ParseError> ReadUnits(Place start, std::size_t hashes, bool raw,
                                      std::vector<Unit> &units);
  std::optional<ParseError> ReadUnit(Place start, bool raw,
                                     std::vector<Unit> &units);

  std::string_view text_;
  std::size_t pos_ = 0;
  std::size_t line_ = 1;
  std::size_t column_ = 1;
  std::vector<Token> tokens_;
};

char32_t Lexer::CurrentAt(std::size_t bytes_ahead) const {
  const std::optional<Decoded> decoded = DecodeAt(text_, pos_ + bytes_ahead);
  return decoded ? decoded->code_point : 0;
}

void Lexer::Advance() {
  const std::optional<Decoded> decoded = DecodeAt(text_, pos_);
  if (!decoded) {
    return;
  }
  pos_ += decoded->length;
  if (decoded->code_point == U'\r' && !AtEnd() && text_[pos_] == '\n') {
    ++pos_;
  }
  if (IsNewline(decoded->code_point)) {
    ++line_;
    column_ = 1;
  } else {
    ++column_;
  }
}

void Lexer::Push(TokenKind kind, Place place, std::string text) {
  Token token;
  token.kind = kind;
  token.text = std::move(text);
  token.line = place.line;
  token.column = place.column;
  tokens_.push_back(std::move(token));
}

void Lexer::PushSpace(Place place) {
  if (tokens_.empty() || tokens_.back().kind != TokenKind::kSpace) {
    Push(TokenKind::kSpace, place);
  }
}

std::expected<std::vector<Token>, ParseError> Lexer::Run() {
  if (const std::optional<ParseError> bad = Validate(text_)) {
    return std::unexpected(*bad);
  }
  if (text_.starts_with("\xef\xbb\xbf")) {
    pos_ = 3;
  }
  while (!AtEnd()) {
    if (const std::optional<ParseError> error = LexOne()) {
      return std::unexpected(*error);
    }
  }
  Push(TokenKind::kEnd, Here());
  return std::move(tokens_);
}

// The token a punctuation character makes, or nothing for any other.
std::optional<TokenKind> PunctuationKind(char32_t c) {
  switch (c) {
    case U'=':
      return TokenKind::kEquals;
    case U'(':
      return TokenKind::kOpenParen;
    case U')':
      return TokenKind::kCloseParen;
    case U'{':
      return TokenKind::kOpenBrace;
    case U'}':
      return TokenKind::kCloseBrace;
    case U';':
      return TokenKind::kSemicolon;
    default:
      return std::nullopt;
  }
}

std::optional<ParseError> Lexer::LexOne() {
  const Place start = Here();
  const char32_t c = Current();
  if (IsSpace(c) || c == U'\\' || LookingAt(U'/', U'*')) {
    return LexSpace();
  }
  if (IsNewline(c)) {
    Advance();
    Push(TokenKind::kNewline, start);
    return std::nullopt;
  }
  if (const std::optional<TokenKind> kind = PunctuationKind(c)) {
    Advance();
    Push(*kind, start);
    return std::nullopt;
  }
  switch (c) {
    case U'/':
      return LexSlash();
    case U'#':
      return LexHash();
    case U'"':
      return LexQuoted();
    default:
      break;
  }
  if (IsIdentifierChar(c)) {
    return LexWord();
  }
  return ParseError{.line = start.line,
                    .column = start.column,
                    .problem = "unexpected character"};
}

// Skips white space and block comments.
std::optional<ParseError> Lexer::SkipSpaceAndComments() {
  while (!AtEnd()) {
    const Place here = Here();
    if (IsSpace(Current())) {
      Advance();
    } else if (LookingAt(U'/', U'*')) {
      if (const std::optional<ParseError> error = SkipBlockComment(here)) {
        return error;
      }
    } else {
      break;
    }
  }
  return std::nullopt;
}

// A run of white space, block comments and escaped line ends, as one token.
std::optional<ParseError> Lexer::LexSpace() {
  PushSpace(Here());
  while (true) {
    if (const std::optional<ParseError> error = SkipSpaceAndComments()) {
      return error;
    }
    if (AtEnd() || Current() != U'\\') {
      return std::nullopt;
    }
    if (const std::optional<ParseError> error = LexEscapedLineEnd(Here())) {
      return error;
    }
  }
}

// A backslash, white space and comments, then the line end (or the end of the
// text) that it escapes.
std::optional<ParseError> Lexer::LexEscapedLineEnd(Place start) {
  Advance();
  if (const std::optional<ParseError> error = SkipSpaceAndComments()) {
    return error;
  }
  if (AtEnd()) {
    return std::nullopt;
  }
  if (IsNewline(Current())) {
    Advance();
    return std::nullopt;
  }
  if (LookingAt(U'/', U'/')) {
    while (!AtEnd() && !IsNewline(Current())) {
      Advance();
    }
    if (!AtEnd()) {
      Advance();
    }
    return std::nullopt;
  }
  return ParseError{.line = start.line,
                    .column = start.column,
                    .problem = "unexpected character"};
}

// Skips a block comment, which may hold block comments.
std::optional<ParseError> Lexer::SkipBlockComment(Place start) {
  std::size_t depth = 1;
  Advance(2);
  while (depth > 0) {
    if (LookingAt(U'/', U'*')) {
      ++depth;
      Advance(2);
    } else if (LookingAt(U'*', U'/')) {
      --depth;
      Advance(2);
    } else if (AtEnd()) {
      return ParseError{.line = start.line,
                        .column = start.column,
                        .problem = "unterminated comment"};
    } else {
      Advance();
    }
  }
  return std::nullopt;
}

// A comment to the end of the line. With its line end it ends a node, as a
// line end does; at the end of the text it is only white space.
void Lexer::LexLineComment(Place start) {
  while (!AtEnd() && !IsNewline(Current())) {
    Advance();
  }
  if (AtEnd()) {
    PushSpace(start);
    return;
  }
  Advance();
  Push(TokenKind::kNewline, start);
}

std::optional<ParseError> Lexer::LexSlash() {
  const Place start = Here();
  if (LookingAt(U'/', U'/')) {
    LexLineComment(start);
    return std::nullopt;
  }
  if (LookingAt(U'/', U'-')) {
    Advance(2);
    Push(TokenKind::kSlashdash, start);
    return std::nullopt;
  }
  return ParseError{.line = start.line,
                    .column = start.column,
                    .problem = "unexpected character"};
}

std::optional<ParseError> Lexer::LexWord() {
  const Place start = Here();
  const std::size_t begin = pos_;
  while (!AtEnd() && IsIdentifierChar(Current())) {
    Advance();
  }
  const std::string_view word = Since(begin);
  if (LooksLikeNumber(word)) {
    const std::optional<NumberValue> number = ParseNumber(word);
    if (!number) {
      return ParseError{.line = start.line,
                        .column = start.column,
                        .problem = "invalid number"};
    }
    Push(TokenKind::kNumber, start, std::string(word));
    tokens_.back().number = number->value;
    tokens_.back().is_integer = number->is_integer;
    return std::nullopt;
  }
  if (IsKeywordWord(word)) {
    return ParseError{
        .line = start.line, .column = start.column, .problem = "bare keyword"};
  }
  Push(TokenKind::kString, start, std::string(word));
  return std::nullopt;
}

double KeywordNumber(const std::string &word) {
  if (word == "nan") {
    return std::nan("");
  }
  return word == "inf" ? HUGE_VAL : -HUGE_VAL;
}

std::optional<ParseError> Lexer::LexHash() {
  const Place start = Here();
  std::size_t hashes = 0;
  while (CurrentAt(hashes) == U'#') {
    ++hashes;
  }
  if (CurrentAt(hashes) == U'"') {
    Advance(hashes);
    return LexString(start, hashes, true);
  }
  if (hashes != 1) {
    return ParseError{.line = start.line,
                      .column = start.column,
                      .problem = "invalid keyword"};
  }
  Advance();
  return LexKeyword(start);
}

// The word after a single `#`: `true`, `false`, `null`, `inf`, `-inf` or
// `nan`.
std::optional<ParseError> Lexer::LexKeyword(Place start) {
  const std::size_t begin = pos_;
  while (!AtEnd() && IsIdentifierChar(Current())) {
    Advance();
  }
  const std::string word(Since(begin));
  if (word == "true" || word == "false" || word == "null") {
    Push(TokenKind::kKeyword, start, "#" + word);
    return std::nullopt;
  }
  if (word == "inf" || word == "-inf" || word == "nan") {
    Push(TokenKind::kNumber, start, "#" + word);
    tokens_.back().number = KeywordNumber(word);
    return std::nullopt;
  }
  return ParseError{
      .line = start.line, .column = start.column, .problem = "invalid keyword"};
}

std::optional<ParseError> Lexer::LexQuoted() {
  return LexString(Here(), 0, false);
}

std::optional<ParseError> Lexer::LexString(Place start, std::size_t hashes,
                                           bool raw) {
  if (AtClosing(3, 0)) {
    return LexMultiLine(start, hashes, raw);
  }
  return LexSingleLine(start, hashes, raw);
}

bool Lexer::AtClosing(std::size_t quotes, std::size_t hashes) const {
  for (std::size_t i = 0; i < quotes; ++i) {
    if (CurrentAt(i) != U'"') {
      return false;
    }
  }
  for (std::size_t i = 0; i < hashes; ++i) {
    if (CurrentAt(quotes + i) != U'#') {
      return false;
    }
  }
  return true;
}

void Lexer::AppendCurrent(std::string &out) {
  const std::size_t begin = pos_;
  Advance();
  out += text_.substr(begin, pos_ - begin);
}

std::optional<ParseError> Lexer::LexSingleLine(Place start, std::size_t hashes,
                                               bool raw) {
  Advance();
  std::string value;
  while (!AtEnd()) {
    if (AtClosing(1, hashes)) {
      Advance(1 + hashes);
      Push(TokenKind::kString, start, std::move(value));
      return std::nullopt;
    }
    if (IsNewline(Current())) {
      return ParseError{
          .line = line_, .column = column_, .problem = "newline in string"};
    }
    if (!raw && Current() == U'\\') {
      if (const std::optional<ParseError> error = ReadEscape(start, value)) {
        return error;
      }
    } else {
      AppendCurrent(value);
    }
  }
  return ParseError{.line = start.line,
                    .column = start.column,
                    .problem = "unterminated string"};
}

// An escape at the cursor, which is at the backslash: appends its character,
// or nothing for escaped white space.
std::optional<ParseError> Lexer::ReadEscape(Place start, std::string &value) {
  const Place at = Here();
  Advance();
  if (AtEnd()) {
    return ParseError{.line = start.line,
                      .column = start.column,
                      .problem = "unterminated string"};
  }
  const char32_t c = Current();
  if (IsSpace(c) || IsNewline(c)) {
    SkipWhiteSpaceEscape();
    return std::nullopt;
  }
  if (c == U'u') {
    return ReadUnicodeEscape(at, value);
  }
  constexpr std::string_view kFrom = "nrt\\\"bfs";
  constexpr std::string_view kTo = "\n\r\t\\\"\b\f ";
  const std::size_t index =
      c < kAscii ? kFrom.find(static_cast<char>(c)) : std::string_view::npos;
  if (index == std::string_view::npos) {
    return ParseError{
        .line = at.line, .column = at.column, .problem = "invalid escape"};
  }
  Advance();
  value += kTo[index];
  return std::nullopt;
}

// Whether a code point is a Unicode scalar value: not a surrogate, and no
// larger than the last code point.
bool IsScalarValue(char32_t code_point) {
  const bool surrogate =
      code_point >= kSurrogateFirst && code_point <= kSurrogateLast;
  return code_point <= kLargestCodePoint && !surrogate;
}

// The digits of a `\u{...}` escape up to its closing brace: the code point,
// or nothing when a character is no hex digit, there are too many digits or
// none, the brace is missing, or the value is a surrogate or too large. The
// cursor is left at the brace.
std::optional<char32_t> Lexer::ReadEscapeDigits() {
  char32_t code_point = 0;
  std::size_t digits = 0;
  while (!AtEnd() && Current() != U'}') {
    const std::optional<int> digit =
        Current() < kAscii ? DigitValue(static_cast<char>(Current()))
                           : std::nullopt;
    if (!digit || ++digits > kMaxEscapeDigits) {
      return std::nullopt;
    }
    code_point = code_point * kHex + static_cast<char32_t>(*digit);
    Advance();
  }
  if (AtEnd() || digits == 0 || !IsScalarValue(code_point)) {
    return std::nullopt;
  }
  return code_point;
}

std::optional<ParseError> Lexer::ReadUnicodeEscape(Place at,
                                                   std::string &value) {
  ParseError invalid{
      .line = at.line, .column = at.column, .problem = "invalid escape"};
  Advance();
  if (Current() != U'{') {
    return invalid;
  }
  Advance();
  const std::optional<char32_t> code_point = ReadEscapeDigits();
  if (!code_point) {
    return invalid;
  }
  Advance();
  AppendUtf8(value, *code_point);
  return std::nullopt;
}

void Lexer::SkipWhiteSpaceEscape() {
  while (!AtEnd() && (IsSpace(Current()) || IsNewline(Current()))) {
    Advance();
  }
}

std::optional<ParseError> Lexer::ReadUnit(Place start, bool raw,
                                          std::vector<Unit> &units) {
  Unit unit;
  unit.line = line_;
  if (IsNewline(Current())) {
    Advance();
    unit.kind = UnitKind::kNewline;
    unit.text = "\n";
  } else if (!raw && Current() == U'\\') {
    if (const std::optional<ParseError> error = ReadEscape(start, unit.text)) {
      return error;
    }
    unit.kind = unit.text.empty() ? UnitKind::kWsEscape : UnitKind::kText;
  } else {
    unit.kind = IsSpace(Current()) ? UnitKind::kSpace : UnitKind::kText;
    AppendCurrent(unit.text);
  }
  units.push_back(std::move(unit));
  return std::nullopt;
}

std::optional<ParseError> Lexer::ReadUnits(Place start, std::size_t hashes,
                                           bool raw, std::vector<Unit> &units) {
  while (!AtClosing(3, hashes)) {
    if (AtEnd()) {
      return ParseError{.line = start.line,
                        .column = start.column,
                        .problem = "unterminated string"};
    }
    if (const std::optional<ParseError> error = ReadUnit(start, raw, units)) {
      return error;
    }
  }
  Advance(3 + hashes);
  return std::nullopt;
}

bool StartsWith(const std::vector<Unit> &units, std::size_t begin,
                std::size_t end, const std::vector<std::string> &prefix) {
  if (end - begin < prefix.size()) {
    return false;
  }
  for (std::size_t i = 0; i < prefix.size(); ++i) {
    if (units[begin + i].kind != UnitKind::kSpace ||
        units[begin + i].text != prefix[i]) {
      return false;
    }
  }
  return true;
}

bool AllSpace(const std::vector<Unit> &units, std::size_t begin,
              std::size_t end) {
  for (std::size_t i = begin; i < end; ++i) {
    if (units[i].kind != UnitKind::kSpace) {
      return false;
    }
  }
  return true;
}

// Where the closing line starts: after the last line end, past the white
// space that ends the units.
std::size_t ClosingLineStart(const std::vector<Unit> &units) {
  std::size_t closing = units.size();
  while (closing > 0 && (units[closing - 1].kind == UnitKind::kSpace ||
                         units[closing - 1].kind == UnitKind::kWsEscape)) {
    --closing;
  }
  return closing;
}

// The white space of the closing line, one string for each unit.
std::vector<std::string> ClosingPrefix(const std::vector<Unit> &units,
                                       std::size_t closing) {
  std::vector<std::string> prefix;
  for (std::size_t i = closing;
       i < units.size() && units[i].kind == UnitKind::kSpace; ++i) {
    prefix.push_back(units[i].text);
  }
  return prefix;
}

// How many units to take off the start of the line [begin, end): the closing
// line's white space, or all of a line that is only white space; nothing when
// the line starts with neither.
std::optional<std::size_t> UnitsToSkip(const std::vector<Unit> &units,
                                       std::size_t begin, std::size_t end,
                                       const std::vector<std::string> &prefix) {
  if (StartsWith(units, begin, end, prefix)) {
    return prefix.size();
  }
  if (AllSpace(units, begin, end)) {
    return end - begin;
  }
  return std::nullopt;
}

// The value of a multi-line string's units: the closing line says what white
// space to take off the start of every other line.
std::expected<std::string, ParseError> Dedent(const std::vector<Unit> &units,
                                              Place start) {
  const std::size_t closing = ClosingLineStart(units);
  if (closing > 0 && units[closing - 1].kind != UnitKind::kNewline) {
    return Fail(start.line, start.column,
                "only white space may come before the closing quotes");
  }
  const std::vector<std::string> prefix = ClosingPrefix(units, closing);
  const std::size_t content_end = closing > 0 ? closing - 1 : 0;
  std::string value;
  std::size_t begin = 0;
  while (begin < content_end) {
    std::size_t end = begin;
    while (end < content_end && units[end].kind != UnitKind::kNewline) {
      ++end;
    }
    const std::optional<std::size_t> skip =
        UnitsToSkip(units, begin, end, prefix);
    if (!skip) {
      return Fail(units[begin].line, 1,
                  "line does not start with the closing line's white space");
    }
    for (std::size_t i = begin + *skip; i < end; ++i) {
      value += units[i].text;
    }
    if (end < content_end) {
      value += '\n';
    }
    begin = end + 1;
  }
  return value;
}

std::optional<ParseError> Lexer::LexMultiLine(Place start, std::size_t hashes,
                                              bool raw) {
  Advance(3);
  if (AtEnd() || !IsNewline(Current())) {
    return ParseError{
        .line = start.line,
        .column = start.column,
        .problem = "multi-line string needs a line end after its quotes"};
  }
  Advance();
  std::vector<Unit> units;
  if (const std::optional<ParseError> error =
          ReadUnits(start, hashes, raw, units)) {
    return error;
  }
  std::expected<std::string, ParseError> value = Dedent(units, start);
  if (!value) {
    return value.error();
  }
  Push(TokenKind::kString, start, std::move(*value));
  return std::nullopt;
}

}  // namespace

std::expected<std::vector<Token>, ParseError> Tokenize(std::string_view text) {
  return Lexer(text).Run();
}

}  // namespace solibre::kdl
