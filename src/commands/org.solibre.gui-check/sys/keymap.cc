// The xkbcommon keymap, compiled and looked up.
#include "keymap.h"

#include <xkbcommon/xkbcommon.h>

#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <utility>

namespace solibre::gui_check {
namespace {

// Left Shift's evdev code 42 plus xkbcommon's offset of 8.
constexpr std::uint32_t kLeftShift = 50;

struct ContextDeleter {
  void operator()(xkb_context *context) const { xkb_context_unref(context); }
};
struct KeymapDeleter {
  void operator()(xkb_keymap *keymap) const { xkb_keymap_unref(keymap); }
};
struct StateDeleter {
  void operator()(xkb_state *state) const { xkb_state_unref(state); }
};

}  // namespace

// The members are destroyed in reverse order: the state, the keymap, then the
// context they come from.
struct Keymap::Impl {
  std::unique_ptr<xkb_context, ContextDeleter> context;
  std::unique_ptr<xkb_keymap, KeymapDeleter> keymap;
  std::unique_ptr<xkb_state, StateDeleter> state;
};

Keymap::Keymap(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}

Keymap::Keymap(Keymap &&other) noexcept = default;

Keymap::~Keymap() = default;

std::expected<Keymap, std::string> Keymap::Compile() {
  auto impl = std::make_unique<Impl>();
  impl->context.reset(xkb_context_new(XKB_CONTEXT_NO_FLAGS));
  if (!impl->context) {
    return std::unexpected("cannot create the xkbcommon context");
  }
  // Null names are the rules, model and layout from the defaults: `evdev`,
  // `pc105` and `us`.
  impl->keymap.reset(xkb_keymap_new_from_names(impl->context.get(), nullptr,
                                               XKB_KEYMAP_COMPILE_NO_FLAGS));
  if (!impl->keymap) {
    return std::unexpected("cannot compile the keymap");
  }
  impl->state.reset(xkb_state_new(impl->keymap.get()));
  if (!impl->state) {
    return std::unexpected("cannot create the keyboard state");
  }
  return Keymap(std::move(impl));
}

Keysyms Keymap::LookUp(std::uint32_t keycode) {
  xkb_state *state = impl_->state.get();
  Keysyms keysyms;
  keysyms.plain = xkb_state_key_get_one_sym(state, keycode);
  xkb_state_update_key(state, kLeftShift, XKB_KEY_DOWN);
  keysyms.shifted = xkb_state_key_get_one_sym(state, keycode);
  xkb_state_update_key(state, kLeftShift, XKB_KEY_UP);
  return keysyms;
}

}  // namespace solibre::gui_check
