#include <array>
#include <cstddef>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <kdl.h>

#include "lexer.h"

namespace solibre::kdl {

namespace {

constexpr std::size_t kMaxDepth = 64;

// What each kind of token is called in a message, in the order of the enum.
constexpr std::array<std::string_view, 13> kKindNames = {"string",
                                                         "number",
                                                         "keyword",
                                                         "=",
                                                         "(",
                                                         ")",
                                                         "{",
                                                         "}",
                                                         ";",
                                                         "/-",
                                                         "white space",
                                                         "line end",
                                                         "end of document"};
static_assert(kKindNames.size() ==
              static_cast<std::size_t>(TokenKind::kEnd) + 1);

std::string_view Describe(TokenKind kind) {
  return kKindNames.at(static_cast<std::size_t>(kind));
}

ParseError ErrorAt(const Token &token, std::string problem) {
  return ParseError{.line = token.line,
                    .column = token.column,
                    .problem = std::move(problem)};
}

ParseError Unexpected(const Token &token) {
  return ErrorAt(token, "unexpected " + std::string(Describe(token.kind)));
}

bool StartsEntry(TokenKind kind) {
  return kind == TokenKind::kString || kind == TokenKind::kNumber ||
         kind == TokenKind::kKeyword || kind == TokenKind::kOpenParen;
}

// What a node has had so far of its children blocks.
struct Blocks {
  bool any = false;   // A block of either kind: no entry may follow.
  bool real = false;  // A block that is not slashdashed: no other may follow.
};

class Parser {
 public:
  explicit Parser(std::vector<Token> tokens) : tokens_(std::move(tokens)) {}

  std::expected<Document, ParseError> Run();

 private:
  // The last token is always the end, which is never moved past.
  [[nodiscard]] const Token &Peek() const { return tokens_[pos_]; }
  const Token &Take();
  void SkipSpace();
  void SkipLineSpace();

  std::optional<ParseError> ParseNodes(std::size_t depth,
                                       std::vector<Node> &out);
  std::optional<ParseError> ParseNode(std::size_t depth, Node &node);
  std::optional<ParseError> ParseType(std::optional<std::string> &type);
  std::optional<ParseError> ParseEntries(std::size_t depth, Node &node);
  std::optional<ParseError> ParseEntry(Node &node, bool slashdash);
  std::optional<ParseError> ParseEntryOrBlock(std::size_t depth, Node &node,
                                              bool slashdash, Blocks &blocks);
  std::optional<ParseError> ParseBlock(std::size_t depth, Node &node,
                                       bool slashdash, Blocks &blocks);
  std::optional<ParseError> ParseValue(Value &value);
  [[nodiscard]] bool AtProperty() const;

  std::vector<Token> tokens_;
  std::size_t pos_ = 0;
};

const Token &Parser::Take() {
  const Token &token = tokens_[pos_];
  if (pos_ + 1 < tokens_.size()) {
    ++pos_;
  }
  return token;
}

void Parser::SkipSpace() {
  while (Peek().kind == TokenKind::kSpace) {
    Take();
  }
}

void Parser::SkipLineSpace() {
  while (Peek().kind == TokenKind::kSpace ||
         Peek().kind == TokenKind::kNewline) {
    Take();
  }
}

std::expected<Document, ParseError> Parser::Run() {
  Document document;
  if (const std::optional<ParseError> error = ParseNodes(0, document.nodes)) {
    return std::unexpected(*error);
  }
  return document;
}

// The parser recurses once for each level of children blocks, which
// kMaxDepth bounds.
// NOLINTBEGIN(misc-no-recursion)

// Nodes up to the end of the document, or at depth, the `}` that closes them.
std::optional<ParseError> Parser::ParseNodes(std::size_t depth,
                                             std::vector<Node> &out) {
  while (true) {
    SkipLineSpace();
    const Token &token = Peek();
    if (token.kind == TokenKind::kEnd) {
      return depth == 0 ? std::nullopt : std::optional(Unexpected(token));
    }
    if (token.kind == TokenKind::kCloseBrace) {
      return depth == 0 ? std::optional(Unexpected(token)) : std::nullopt;
    }
    const bool slashdash = token.kind == TokenKind::kSlashdash;
    if (slashdash) {
      Take();
      SkipLineSpace();
    }
    Node node;
    if (const std::optional<ParseError> error = ParseNode(depth, node)) {
      return error;
    }
    if (!slashdash) {
      out.push_back(std::move(node));
    }
  }
}

std::optional<ParseError> Parser::ParseNode(std::size_t depth, Node &node) {
  node.line = Peek().line;
  node.column = Peek().column;
  if (Peek().kind == TokenKind::kOpenParen) {
    if (const std::optional<ParseError> error = ParseType(node.type)) {
      return error;
    }
    SkipSpace();
  }
  if (Peek().kind != TokenKind::kString) {
    return Unexpected(Peek());
  }
  node.name = Take().text;
  return ParseEntries(depth, node);
}

// A type annotation: `(`, a string, `)`, with white space allowed inside.
std::optional<ParseError> Parser::ParseType(std::optional<std::string> &type) {
  Take();
  SkipSpace();
  if (Peek().kind != TokenKind::kString) {
    return Unexpected(Peek());
  }
  type = Take().text;
  SkipSpace();
  if (Peek().kind != TokenKind::kCloseParen) {
    return Unexpected(Peek());
  }
  Take();
  return std::nullopt;
}

// What a token does where a node's entries could continue.
enum class EntryRole {
  kSpace,        // White space: an entry may follow.
  kEndsTaken,    // A line end or `;`: ends the node, and is taken.
  kEndsLeft,     // The end of the text or `}`: ends the node, and is left.
  kMisplaced,    // `=` or `)`: not allowed here.
  kStartsEntry,  // Anything else starts an argument, property or block.
};

EntryRole RoleOf(TokenKind kind) {
  switch (kind) {
    case TokenKind::kSpace:
      return EntryRole::kSpace;
    case TokenKind::kNewline:
    case TokenKind::kSemicolon:
      return EntryRole::kEndsTaken;
    case TokenKind::kEnd:
    case TokenKind::kCloseBrace:
      return EntryRole::kEndsLeft;
    case TokenKind::kEquals:
    case TokenKind::kCloseParen:
      return EntryRole::kMisplaced;
    default:
      return EntryRole::kStartsEntry;
  }
}

// The arguments, properties and children blocks of a node, and the terminator
// that ends it.
std::optional<ParseError> Parser::ParseEntries(std::size_t depth, Node &node) {
  bool spaced = false;
  Blocks blocks;
  while (true) {
    const Token &token = Peek();
    switch (RoleOf(token.kind)) {
      case EntryRole::kSpace:
        Take();
        spaced = true;
        continue;
      case EntryRole::kEndsTaken:
        Take();
        return std::nullopt;
      case EntryRole::kEndsLeft:
        return std::nullopt;
      case EntryRole::kMisplaced:
        return Unexpected(token);
      case EntryRole::kStartsEntry:
        break;
    }
    if (!spaced) {
      return ErrorAt(token, "expected white space");
    }
    spaced = false;
    const bool slashdash = token.kind == TokenKind::kSlashdash;
    if (slashdash) {
      Take();
      SkipLineSpace();
    }
    if (const std::optional<ParseError> error =
            ParseEntryOrBlock(depth, node, slashdash, blocks)) {
      return error;
    }
  }
}

std::optional<ParseError> Parser::ParseEntryOrBlock(std::size_t depth,
                                                    Node &node, bool slashdash,
                                                    Blocks &blocks) {
  const Token &token = Peek();
  if (token.kind == TokenKind::kOpenBrace) {
    return ParseBlock(depth, node, slashdash, blocks);
  }
  if (blocks.any && StartsEntry(token.kind)) {
    return ErrorAt(token, "entry after the children block");
  }
  return ParseEntry(node, slashdash);
}

// A children block. Its nodes are kept unless it is slashdashed.
std::optional<ParseError> Parser::ParseBlock(std::size_t depth, Node &node,
                                             bool slashdash, Blocks &blocks) {
  const Token &open = Take();
  if (blocks.real && !slashdash) {
    return ErrorAt(open, "second children block");
  }
  if (depth >= kMaxDepth) {
    return ErrorAt(open, "nested too deeply");
  }
  std::vector<Node> children;
  if (const std::optional<ParseError> error = ParseNodes(depth + 1, children)) {
    return error;
  }
  Take();
  blocks.any = true;
  if (!slashdash) {
    blocks.real = true;
    node.has_children = true;
    node.children = std::move(children);
  }
  return std::nullopt;
}

// NOLINTEND(misc-no-recursion)

// Whether the next entry is a property: a string, white space, then `=`.
bool Parser::AtProperty() const {
  if (Peek().kind != TokenKind::kString) {
    return false;
  }
  std::size_t next = pos_ + 1;
  while (tokens_[next].kind == TokenKind::kSpace) {
    ++next;
  }
  return tokens_[next].kind == TokenKind::kEquals;
}

// An argument or a property. A slashdashed one is parsed and dropped.
std::optional<ParseError> Parser::ParseEntry(Node &node, bool slashdash) {
  const bool property = AtProperty();
  std::string key;
  if (property) {
    key = Take().text;
    SkipSpace();
    Take();
    SkipSpace();
  }
  Value value;
  if (const std::optional<ParseError> error = ParseValue(value)) {
    return error;
  }
  if (slashdash) {
    return std::nullopt;
  }
  if (!property) {
    node.arguments.push_back(std::move(value));
    return std::nullopt;
  }
  for (auto &[name, existing] : node.properties) {
    if (name == key) {
      existing = std::move(value);
      return std::nullopt;
    }
  }
  node.properties.emplace_back(std::move(key), std::move(value));
  return std::nullopt;
}

std::optional<ParseError> Parser::ParseValue(Value &value) {
  if (Peek().kind == TokenKind::kOpenParen) {
    if (const std::optional<ParseError> error = ParseType(value.type)) {
      return error;
    }
    SkipSpace();
  }
  const Token &token = Take();
  switch (token.kind) {
    case TokenKind::kString:
      value.data = token.text;
      break;
    case TokenKind::kNumber:
      value.data = Number{.text = token.text,
                          .value = token.number,
                          .is_integer = token.is_integer};
      break;
    case TokenKind::kKeyword:
      if (token.text == "#null") {
        value.data = Null{};
      } else {
        value.data = token.text == "#true";
      }
      break;
    default:
      return Unexpected(token);
  }
  return std::nullopt;
}

}  // namespace

std::expected<Document, ParseError> Parse(std::string_view text) {
  std::expected<std::vector<Token>, ParseError> tokens = Tokenize(text);
  if (!tokens) {
    return std::unexpected(tokens.error());
  }
  return Parser(std::move(*tokens)).Run();
}

}  // namespace solibre::kdl
