// The KDL lexer: text to tokens. Pure; no system call.
#ifndef SOLIBRE_KDL_CORE_LEXER_H_
#define SOLIBRE_KDL_CORE_LEXER_H_

#include <cstddef>
#include <expected>
#include <string>
#include <string_view>
#include <vector>

#include <kdl.h>

namespace solibre::kdl {

enum class TokenKind {
  kString,      // Any of the four string forms; `text` is the value.
  kNumber,      // `text` is as written, `number` and `is_integer` its value.
  kKeyword,     // `#true`, `#false` or `#null`, as written in `text`.
  kEquals,      // =
  kOpenParen,   // (
  kCloseParen,  // )
  kOpenBrace,   // {
  kCloseBrace,  // }
  kSemicolon,   // ;
  kSlashdash,   // /-
  kSpace,       // White space, block comments and escaped line ends.
  kNewline,     // A line end, or a line comment and its line end.
  kEnd,         // The end of the text; always the last token.
};

struct Token {
  TokenKind kind = TokenKind::kEnd;
  std::string text;
  double number = 0;
  bool is_integer = false;
  std::size_t line = 1;    // 1-based
  std::size_t column = 1;  // 1-based, in code points
};

/// Splits a whole document into tokens, or says where and why it can't.
std::expected<std::vector<Token>, ParseError> Tokenize(std::string_view text);

}  // namespace solibre::kdl

#endif  // SOLIBRE_KDL_CORE_LEXER_H_
