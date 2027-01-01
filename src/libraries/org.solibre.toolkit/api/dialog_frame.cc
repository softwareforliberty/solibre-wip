// The frame every dialog is made in: its window, card, buttons and the ways
// out of it.
#include "dialog_frame.h"

// jscpd:ignore-start (each file names the headers it uses)
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
// jscpd:ignore-end

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/card_layout.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/dialog.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
#include <solibre/toolkit/window.h>

#include "core/looks.h"
#include "core/window_model.h"
#include "core_access.h"
#include "window_node.h"

namespace solibre::toolkit::detail {

namespace {

constexpr std::uint32_t kReturn = 0xff0d;
constexpr std::uint32_t kKeypadEnter = 0xff8d;
constexpr std::uint32_t kEscape = 0xff1b;

// Adds the text, which grows to fill what the buttons leave.
std::expected<void, Error> AddText(Column &column, const std::string &text,
                                   DialogState &state) {
  auto label = Label::Body(text, "text.body");
  if (!label) {
    return std::unexpected(label.error());
  }
  Ignore((*label)->SetWrap(Wrap::kWords));
  Ignore((*label)->SetGrow(1));
  const auto added = column.Add(std::move(*label));
  if (!added) {
    return std::unexpected(added.error());
  }
  state.Keep(added->get());
  return {};
}

// Adds the dialog's own content, if it has any.
std::expected<void, Error> AddContent(Column &column,
                                      std::unique_ptr<Widget> content) {
  if (!content) {
    return {};
  }
  const auto added = column.Add(std::move(content));
  if (!added) {
    return std::unexpected(added.error());
  }
  return {};
}

// Adds the row of buttons, aligned to the end, each answering with its index.
std::expected<void, Error> AddButtons(Column &column,
                                      const std::vector<ButtonSpec> &specs,
                                      DialogState &state) {
  if (specs.empty()) {
    return {};
  }
  const auto added = AddButtonRow(column);
  if (!added) {
    return std::unexpected(added.error());
  }
  Row &row = added->get();
  for (std::size_t index = 0; index < specs.size(); ++index) {
    auto button = std::make_unique<Button>(specs[index].title);
    if (specs[index].role == ButtonRole::kDestructive) {
      Ignore(button->SetFill("button.destructive.fill"));
    }
    button->OnClicked([&state, index] { state.Pressed(index); });
    const auto placed = row.Add(std::move(button));
    if (!placed) {
      return std::unexpected(placed.error());
    }
    state.Keep(placed->get());
  }
  return {};
}

// Has the window answer for Return, Escape, the close button and Super+W.
void WatchWindow(Window &window, DialogState &state) {
  window.OnClose([&state] {
    state.LeftBy(WayOut::kCloseButton);
    // The dialog closes its window itself, once it has answered.
    return false;
  });
  window.OnKey([&state](const Key &key) {
    if (!key.pressed) {
      return;
    }
    if (key.keysym == kReturn || key.keysym == kKeypadEnter) {
      state.Entered();
    } else if (key.keysym == kEscape) {
      state.LeftBy(WayOut::kEscape);
    }
  });
}

// Whether the buttons are one to three of 1 to 64 bytes, with at most one
// cancel and one default, or none where the shape allows it.
bool ButtonsFit(const DialogShape &shape) {
  const std::vector<ButtonSpec> &buttons = shape.buttons;
  const auto with = [&buttons](ButtonRole role) {
    return std::ranges::count(buttons, role, &ButtonSpec::role);
  };
  if ((buttons.empty() && !shape.may_be_buttonless) ||
      buttons.size() > kMostDialogButtons || with(ButtonRole::kCancel) > 1 ||
      with(ButtonRole::kDefault) > 1) {
    return false;
  }
  return std::ranges::all_of(buttons, [](const ButtonSpec &button) {
    return !button.title.empty() && button.title.size() <= kMostButtonBytes;
  });
}

// The index of the one button of `role`, or none.
std::optional<std::size_t> IndexOfRole(const std::vector<ButtonSpec> &buttons,
                                       ButtonRole role) {
  const auto found = std::ranges::find(buttons, role, &ButtonSpec::role);
  if (found == buttons.end()) {
    return std::nullopt;
  }
  return static_cast<std::size_t>(found - buttons.begin());
}

}  // namespace

std::expected<void, Error> DialogFrame::Open(
    Application &application, const std::shared_ptr<Dialog> &dialog,
    std::optional<std::reference_wrapper<Window>> owner,
    const std::string &title, const std::string &text, DialogShape shape) {
  if (!ButtonsFit(shape)) {
    return std::unexpected(Error::kOutOfRange);
  }
  const Size size{.width = kDialogWidth, .height = shape.height};
  WindowSpec spec{.title = title,
                  .size = size,
                  .minimum = size,
                  .resizable = false,
                  .kind = WindowKind::kNormal,
                  .buttons = static_cast<std::uint8_t>(shape.close_button)};
  if (owner) {
    if (!CoreAccess::OwnsShownNormalWindow(application, owner->get())) {
      return std::unexpected(Error::kOutOfRange);
    }
    spec.owner = CoreAccess::WindowId(owner->get());
  }
  auto made = CoreAccess::MakeWindow(application, std::move(spec));
  if (!made) {
    return std::unexpected(made.error());
  }
  Window &window = made->get();
  DialogState &state = *dialog->state_;
  state.window_ = &window;
  state.cancel_ = IndexOfRole(shape.buttons, ButtonRole::kCancel);
  state.default_ = IndexOfRole(shape.buttons, ButtonRole::kDefault);
  if (shape.message) {
    state.cancel_ = 0;
    state.default_ = 0;
  }
  WatchWindow(window, state);
  const auto card = SetCardContent(window);
  const auto built =
      card ? AddText(card->get(), text, state)
                 .and_then([&] {
                   return AddContent(card->get(), std::move(shape.content));
                 })
                 .and_then([&] {
                   return AddButtons(card->get(), shape.buttons, state);
                 })
           : std::expected<void, Error>(std::unexpected(card.error()));
  if (!built) {
    // Nothing was sent of the window yet: it closes unseen.
    window.Close();
    return std::unexpected(built.error());
  }
  CoreAccess::NodeOf(window).Hold(dialog);
  if (owner) {
    // The dialog answers none when its owner closes, whichever way.
    CoreAccess::NodeOf(owner->get()).OnClosing(dialog, [&state] {
      state.LeftBy(WayOut::kOwnerClosed);
    });
  }
  return {};
}

}  // namespace solibre::toolkit::detail
