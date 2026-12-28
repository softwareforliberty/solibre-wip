#include "text_keys.h"

#include <array>
#include <cstdint>
#include <optional>

#include "scene/keysyms.h"

namespace solibre::display {
namespace {

// What a move or deletion key does with no other modifier, with Alt and with
// Super; a row names none for a modifier it doesn't take.
struct Row {
  std::uint32_t keysym;
  std::optional<TextCommand> plain;
  std::optional<TextCommand> alt;
  std::optional<TextCommand> super;
};

constexpr std::array<Row, 6> kRows{{
    {keysym::kLeft, TextCommand::kLeft, TextCommand::kWordLeft,
     TextCommand::kLineStart},
    {keysym::kRight, TextCommand::kRight, TextCommand::kWordRight,
     TextCommand::kLineEnd},
    {keysym::kHome, TextCommand::kLineStart, std::nullopt, std::nullopt},
    {keysym::kEnd, TextCommand::kLineEnd, std::nullopt, std::nullopt},
    {keysym::kBackSpace, TextCommand::kBackspace, TextCommand::kWordBackspace,
     std::nullopt},
    {keysym::kDelete, TextCommand::kDelete, TextCommand::kWordDelete,
     std::nullopt},
}};

// The Area keys, with Super+Up and Super+Down that a field takes too.
constexpr std::array<Row, 4> kAreaRows{{
    {keysym::kUp, TextCommand::kUp, std::nullopt, TextCommand::kTextStart},
    {keysym::kDown, TextCommand::kDown, std::nullopt, TextCommand::kTextEnd},
    {keysym::kPageUp, TextCommand::kPageUp, std::nullopt, std::nullopt},
    {keysym::kPageDown, TextCommand::kPageDown, std::nullopt, std::nullopt},
}};

// A field has no lines above or below: Super+Up and Super+Down only.
constexpr std::array<Row, 2> kFieldRows{{
    {keysym::kUp, std::nullopt, std::nullopt, TextCommand::kTextStart},
    {keysym::kDown, std::nullopt, std::nullopt, TextCommand::kTextEnd},
}};

std::optional<TextCommand> FromRow(const Row &row, const Modifiers &held) {
  if (held.alt && held.super) {
    return std::nullopt;
  }
  if (held.alt) {
    return row.alt;
  }
  return held.super ? row.super : row.plain;
}

template <typename Rows>
std::optional<TextCommand> Find(const Rows &rows, std::uint32_t key,
                                const Modifiers &held) {
  for (const Row &row : rows) {
    if (row.keysym == key) {
      return FromRow(row, held);
    }
  }
  return std::nullopt;
}

// Super with a letter: select all, undo and redo.
std::optional<TextCommand> SuperLetter(std::uint32_t key,
                                       const Modifiers &held) {
  if (key == keysym::kLowerA || key == keysym::kUpperA) {
    return held.shift ? std::nullopt
                      : std::optional<TextCommand>(TextCommand::kSelectAll);
  }
  if (key == keysym::kLowerZ || key == keysym::kUpperZ) {
    return held.shift ? TextCommand::kRedo : TextCommand::kUndo;
  }
  return std::nullopt;
}

}  // namespace

std::optional<TextCommand> TextCommandOf(std::uint32_t keysym,
                                         const Modifiers &held,
                                         TextTarget target) {
  if (held.control) {
    return std::nullopt;
  }
  if (held.super && !held.alt) {
    if (const auto letter = SuperLetter(keysym, held)) {
      return letter;
    }
  }
  if (const auto command = Find(kRows, keysym, held)) {
    return command;
  }
  return target == TextTarget::kArea ? Find(kAreaRows, keysym, held)
                                     : Find(kFieldRows, keysym, held);
}

}  // namespace solibre::display
