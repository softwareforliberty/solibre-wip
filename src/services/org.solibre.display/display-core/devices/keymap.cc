// xkbcommon behind the keymap.
#include "devices/keymap.h"

#include <xkbcommon/xkbcommon.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "core/input_events.h"
#include "core/settings.h"
#include "core/shortcuts.h"

namespace solibre::display {

namespace {

// An xkbcommon object, given back with its own unref function.
template <typename T>
using Owned = std::unique_ptr<T, void (*)(T *)>;

// xkbcommon's keycodes are evdev's plus 8.
constexpr std::uint32_t kEvdevOffset = 8;

const char *NameOrDefault(const std::string &name) {
  return name.empty() ? nullptr : name.c_str();
}

/// The text of a key: asked for its size first, so that it never passes the
/// end of the buffer however long it is.
std::string TextOf(xkb_state *state, xkb_keycode_t code) {
  const int size = xkb_state_key_get_utf8(state, code, nullptr, 0);
  if (size <= 0) {
    return {};
  }
  std::vector<char> buffer(static_cast<std::size_t>(size) + 1);
  xkb_state_key_get_utf8(state, code, buffer.data(), buffer.size());
  return {buffer.data(), static_cast<std::size_t>(size)};
}

// A key's keysyms at levels 1 and 2 of a layout.
struct Levels {
  std::uint32_t first = 0;
  std::uint32_t second = 0;
};

// The keysym the key has at the level (0 for the first) of the layout, or 0
// when it has none.
std::uint32_t LevelSym(xkb_keymap *keymap, xkb_keycode_t code,
                       xkb_layout_index_t layout, xkb_level_index_t level) {
  const xkb_keysym_t *syms = nullptr;
  const int count =
      xkb_keymap_key_get_syms_by_level(keymap, code, layout, level, &syms);
  return count > 0 ? std::span(syms, static_cast<std::size_t>(count)).front()
                   : 0;
}

Levels LevelsIn(xkb_keymap *keymap, xkb_keycode_t code,
                xkb_layout_index_t layout) {
  return {.first = LevelSym(keymap, code, layout, 0),
          .second = LevelSym(keymap, code, layout, 1)};
}

bool GivesShortcutKey(const Levels &levels) {
  return ShortcutKeyOf(levels.first) || ShortcutKeyOf(levels.second);
}

// The levels a shortcut matches (R29): those of the active layout, or when
// they give no shortcut key, those of the first layout of the keymap that
// does, so that Super+Q works with a Cyrillic layout active.
Levels ShortcutLevels(xkb_keymap *keymap, xkb_state *state,
                      xkb_keycode_t code) {
  const xkb_layout_index_t active = xkb_state_key_get_layout(state, code);
  const Levels levels = LevelsIn(keymap, code, active);
  if (GivesShortcutKey(levels)) {
    return levels;
  }
  const xkb_layout_index_t layouts =
      xkb_keymap_num_layouts_for_key(keymap, code);
  for (xkb_layout_index_t layout = 0; layout < layouts; ++layout) {
    const Levels other = LevelsIn(keymap, code, layout);
    if (layout != active && GivesShortcutKey(other)) {
      return other;
    }
  }
  return levels;
}

}  // namespace

// The members are destroyed in reverse order: the state, the keymap, then the
// context they come from.
struct Keymap::Impl {
  Owned<xkb_context> context{nullptr, xkb_context_unref};
  Owned<xkb_keymap> keymap{nullptr, xkb_keymap_unref};
  Owned<xkb_state> state{nullptr, xkb_state_unref};
};

Keymap::Keymap(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Keymap::~Keymap() = default;

std::expected<std::unique_ptr<Keymap>, std::string> Keymap::Compile(
    const KeyboardSettings &settings) {
  auto impl = std::make_unique<Impl>();
  impl->context.reset(xkb_context_new(XKB_CONTEXT_NO_FLAGS));
  if (!impl->context) {
    return std::unexpected("cannot create the xkbcommon context");
  }
  xkb_context_set_log_level(impl->context.get(), XKB_LOG_LEVEL_CRITICAL);
  // A name left empty takes xkbcommon's default for it.
  const xkb_rule_names names = {.rules = NameOrDefault(settings.rules),
                                .model = NameOrDefault(settings.model),
                                .layout = NameOrDefault(settings.layout),
                                .variant = NameOrDefault(settings.variant),
                                .options = NameOrDefault(settings.options)};
  impl->keymap.reset(xkb_keymap_new_from_names(impl->context.get(), &names,
                                               XKB_KEYMAP_COMPILE_NO_FLAGS));
  if (impl->keymap) {
    impl->state.reset(xkb_state_new(impl->keymap.get()));
  }
  if (!impl->keymap || !impl->state) {
    return std::unexpected(impl->keymap ? "cannot create the keyboard state"
                                        : "cannot compile the keymap");
  }
  return std::unique_ptr<Keymap>(new Keymap(std::move(impl)));
}

InputEvent Keymap::Key(std::uint32_t evdev_code, bool pressed) {
  xkb_state *const state = impl_->state.get();
  const xkb_keycode_t code = evdev_code + kEvdevOffset;
  const std::uint32_t keysym = xkb_state_key_get_one_sym(state, code);
  InputEvent event = KeyRelease{.keysym = keysym, .keycode = evdev_code};
  if (pressed) {
    const bool repeats = xkb_keymap_key_repeats(impl_->keymap.get(), code) != 0;
    const Levels levels = ShortcutLevels(impl_->keymap.get(), state, code);
    event = KeyPress{.text = TextOf(state, code),
                     .keysym = keysym,
                     .keycode = evdev_code,
                     .repeats = repeats,
                     .level1 = levels.first,
                     .level2 = levels.second};
  }
  xkb_state_update_key(state, code, pressed ? XKB_KEY_DOWN : XKB_KEY_UP);
  return event;
}

}  // namespace solibre::display
