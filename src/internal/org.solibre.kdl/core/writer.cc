// The KDL writer (config-service R58): a document as KDL v2 text.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <expected>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

#include <kdl.h>

#include "utf8.h"

namespace solibre::kdl {

namespace {

// Children blocks nest at most this deep, as the parser's limit has it.
constexpr std::size_t kMaxDepth = 64;
constexpr std::size_t kIndentWidth = 4;

const char *const kNotUtf8 = "not UTF-8";
const char *const kTooDeep = "nested too deeply";

bool IsBareStart(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

bool IsBareChar(char c) {
  return IsBareStart(c) || (c >= '0' && c <= '9') || c == '-';
}

// The words that a bare name may not be, as KDL gives them a meaning.
bool IsKeyword(std::string_view name) {
  return name == "true" || name == "false" || name == "null" || name == "inf" ||
         name == "nan";
}

// Whether the text is a name that can stand without quotes: letters, digits,
// `_` and `-`, starting with a letter or `_`, and no keyword.
bool CanBeBare(std::string_view name) {
  if (name.empty() || !IsBareStart(name.front()) || IsKeyword(name)) {
    return false;
  }
  return std::ranges::all_of(name, IsBareChar);
}

// A span of code points, ends included.
struct CodePoints {
  char32_t first;
  char32_t last;
};

// The code points that a quoted string spells with an escape, which KDL
// disallows in the text of a document: the controls, DEL, NEL, the line and
// paragraph separators, the left-to-right and right-to-left marks, the
// embeddings and overrides, the isolates, and the byte order mark.
constexpr std::array<CodePoints, 8> kEscaped = {{{0x0, 0x1f},
                                                 {0x7f, 0x7f},
                                                 {0x85, 0x85},
                                                 {0x2028, 0x2029},
                                                 {0x200e, 0x200f},
                                                 {0x202a, 0x202e},
                                                 {0x2066, 0x2069},
                                                 {0xfeff, 0xfeff}}};

bool NeedsEscape(char32_t c) {
  return std::ranges::any_of(kEscaped, [c](const CodePoints &range) {
    return c >= range.first && c <= range.last;
  });
}

// The escape of a code point: its letter where KDL has one, `\u{hex}` else.
void AppendEscape(std::string &out, char32_t c) {
  switch (c) {
    case U'\n':
      out += "\\n";
      return;
    case U'\r':
      out += "\\r";
      return;
    case U'\t':
      out += "\\t";
      return;
    case U'\b':
      out += "\\b";
      return;
    case U'\f':
      out += "\\f";
      return;
    default:
      break;
  }
  out += std::format("\\u{{{:x}}}", static_cast<unsigned>(c));
}

// A quoted string with its escapes, or nothing for text that isn't UTF-8.
std::optional<std::string> Quote(std::string_view text) {
  std::string out = "\"";
  std::size_t at = 0;
  while (at < text.size()) {
    const std::optional<Decoded> decoded = DecodeAt(text, at);
    if (!decoded) {
      return std::nullopt;
    }
    const char32_t c = decoded->code_point;
    if (c == U'"') {
      out += "\\\"";
    } else if (c == U'\\') {
      out += "\\\\";
    } else if (NeedsEscape(c)) {
      AppendEscape(out, c);
    } else {
      out.append(text.substr(at, decoded->length));
    }
    at += decoded->length;
  }
  out += '"';
  return out;
}

// A name, bare when it can be and quoted otherwise.
std::optional<std::string> Name(std::string_view name) {
  if (CanBeBare(name)) {
    return std::string(name);
  }
  return Quote(name);
}

// A number that has no text, from its value: the shortest text that reads
// back as the same double, with a `.0` when it is not an integer and has no
// mark of one.
std::string NumberFromValue(const Number &number) {
  if (std::isnan(number.value)) {
    return "#nan";
  }
  if (std::isinf(number.value)) {
    return number.value > 0 ? "#inf" : "#-inf";
  }
  std::string text = std::format("{}", number.value);
  if (!number.is_integer && text.find_first_of(".eE") == std::string::npos) {
    text += ".0";
  }
  return text;
}

// The keyword a value that is neither text nor a number is written as.
std::string_view KeywordText(const Value &value) {
  const auto *flag = std::get_if<bool>(&value.data);
  if (flag == nullptr) {
    return "#null";
  }
  return *flag ? "#true" : "#false";
}

// A value with its type annotation, or nothing for text that isn't UTF-8.
std::optional<std::string> ValueText(const Value &value) {
  std::string out;
  if (value.type) {
    const std::optional<std::string> type = Name(*value.type);
    if (!type) {
      return std::nullopt;
    }
    out += "(" + *type + ")";
  }
  if (const auto *text = std::get_if<std::string>(&value.data)) {
    const std::optional<std::string> quoted = Quote(*text);
    if (!quoted) {
      return std::nullopt;
    }
    out += *quoted;
  } else if (const auto *number = std::get_if<Number>(&value.data)) {
    out += number->text.empty() ? NumberFromValue(*number) : number->text;
  } else {
    out += KeywordText(value);
  }
  return out;
}

// The text of one node's line, up to its children block, or nothing for any
// text in it that isn't UTF-8.
std::optional<std::string> NodeHead(const Node &node) {
  std::string out;
  if (node.type) {
    const std::optional<std::string> type = Name(*node.type);
    if (!type) {
      return std::nullopt;
    }
    out += "(" + *type + ")";
  }
  const std::optional<std::string> name = Name(node.name);
  if (!name) {
    return std::nullopt;
  }
  out += *name;
  for (const Value &argument : node.arguments) {
    const std::optional<std::string> text = ValueText(argument);
    if (!text) {
      return std::nullopt;
    }
    out += " " + *text;
  }
  for (const auto &[key, value] : node.properties) {
    const std::optional<std::string> key_text = Name(key);
    const std::optional<std::string> value_text = ValueText(value);
    if (!key_text || !value_text) {
      return std::nullopt;
    }
    out += " " + *key_text + "=" + *value_text;
  }
  return out;
}

// Writes a node and its children at a depth. The recursion is as deep as the
// children blocks, which `kMaxDepth` bounds.
// NOLINTBEGIN(misc-no-recursion)
std::expected<void, WriteError> WriteNode(const Node &node, std::size_t depth,
                                          std::string &out) {
  if (node.has_children && depth >= kMaxDepth) {
    return std::unexpected(WriteError{kTooDeep});
  }
  const std::optional<std::string> head = NodeHead(node);
  if (!head) {
    return std::unexpected(WriteError{kNotUtf8});
  }
  const std::string indent(depth * kIndentWidth, ' ');
  out += indent + *head;
  if (node.has_children) {
    out += " {";
    out += node.children.empty() ? "" : "\n";
    for (const Node &child : node.children) {
      if (auto written = WriteNode(child, depth + 1, out); !written) {
        return written;
      }
    }
    out += node.children.empty() ? "" : indent;
    out += "}";
  }
  out += '\n';
  return {};
}
// NOLINTEND(misc-no-recursion)

}  // namespace

std::expected<std::string, WriteError> Write(const Document &document) {
  std::string out;
  for (const Node &node : document.nodes) {
    if (auto written = WriteNode(node, 0, out); !written) {
      return std::unexpected(written.error());
    }
  }
  return out;
}

}  // namespace solibre::kdl
