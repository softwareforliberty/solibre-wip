// xkbcommon behind the keymap.
#include "devices/keymap.h"

#include <xkbcommon/xkbcommon-keysyms.h>
#include <xkbcommon/xkbcommon.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/input_events.h"
#include "core/settings.h"

namespace solibre::display {

namespace {

struct ContextDeleter {
  void operator()(xkb_context *context) const { xkb_context_unref(context); }
};
struct KeymapDeleter {
  void operator()(xkb_keymap *keymap) const { xkb_keymap_unref(keymap); }
};
struct StateDeleter {
  void operator()(xkb_state *state) const { xkb_state_unref(state); }
};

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

}  // namespace

struct Keymap::Impl {
  std::unique_ptr<xkb_context, ContextDeleter> context;
  std::unique_ptr<xkb_keymap, KeymapDeleter> keymap;
  std::unique_ptr<xkb_state, StateDeleter> state;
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
  const xkb_rule_names names = {
      NameOrDefault(settings.rules), NameOrDefault(settings.model),
      NameOrDefault(settings.layout), NameOrDefault(settings.variant),
      NameOrDefault(settings.options)};
  impl->keymap.reset(xkb_keymap_new_from_names(impl->context.get(), &names,
                                               XKB_KEYMAP_COMPILE_NO_FLAGS));
  if (!impl->keymap) {
    return std::unexpected("cannot compile the keymap");
  }
  impl->state.reset(xkb_state_new(impl->keymap.get()));
  if (!impl->state) {
    return std::unexpected("cannot create the keyboard state");
  }
  return std::unique_ptr<Keymap>(new Keymap(std::move(impl)));
}

std::optional<KeyPress> Keymap::Key(std::uint32_t evdev_code, bool pressed) {
  xkb_state *const state = impl_->state.get();
  const xkb_keycode_t code = evdev_code + kEvdevOffset;
  std::optional<KeyPress> press;
  if (pressed) {
    press =
        KeyPress{TextOf(state, code),
                 xkb_state_key_get_one_sym(state, code) == XKB_KEY_BackSpace};
  }
  xkb_state_update_key(state, code, pressed ? XKB_KEY_DOWN : XKB_KEY_UP);
  return press;
}

}  // namespace solibre::display
