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
    {.keysym = keysym::kLeft,
     .plain = TextCommand::kLeft,
     .alt = TextCommand::kWordLeft,
     .super = TextCommand::kLineStart},
    {.keysym = keysym::kRight,
     .plain = TextCommand::kRight,
     .alt = TextCommand::kWordRight,
     .super = TextCommand::kLineEnd},
    {.keysym = keysym::kHome,
     .plain = TextCommand::kLineStart,
     .alt = std::nullopt,
     .super = std::nullopt},
    {.keysym = keysym::kEnd,
     .plain = TextCommand::kLineEnd,
     .alt = std::nullopt,
     .super = std::nullopt},
    {.keysym = keysym::kBackSpace,
     .plain = TextCommand::kBackspace,
     .alt = TextCommand::kWordBackspace,
     .super = std::nullopt},
    {.keysym = keysym::kDelete,
     .plain = TextCommand::kDelete,
     .alt = TextCommand::kWordDelete,
     .super = std::nullopt},
}};

// The Area keys, with Super+Up and Super+Down that a field takes too.
constexpr std::array<Row, 4> kAreaRows{{
    {.keysym = keysym::kUp,
     .plain = TextCommand::kUp,
     .alt = std::nullopt,
     .super = TextCommand::kTextStart},
    {.keysym = keysym::kDown,
     .plain = TextCommand::kDown,
     .alt = std::nullopt,
     .super = TextCommand::kTextEnd},
    {.keysym = keysym::kPageUp,
     .plain = TextCommand::kPageUp,
     .alt = std::nullopt,
     .super = std::nullopt},
    {.keysym = keysym::kPageDown,
     .plain = TextCommand::kPageDown,
     .alt = std::nullopt,
     .super = std::nullopt},
}};

// A field has no lines above or below: Super+Up and Super+Down only.
constexpr std::array<Row, 2> kFieldRows{{
    {.keysym = keysym::kUp,
     .plain = std::nullopt,
     .alt = std::nullopt,
     .super = TextCommand::kTextStart},
    {.keysym = keysym::kDown,
     .plain = std::nullopt,
     .alt = std::nullopt,
     .super = TextCommand::kTextEnd},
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
