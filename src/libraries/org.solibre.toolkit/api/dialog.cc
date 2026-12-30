#include <solibre/toolkit/dialog.h>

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
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>

#include "core/looks.h"
#include "core/window_model.h"
#include "core_access.h"
#include "window_node.h"

namespace solibre::toolkit {

namespace detail {

namespace {

constexpr std::uint32_t kReturn = 0xff0d;
constexpr std::uint32_t kKeypadEnter = 0xff8d;
constexpr std::uint32_t kEscape = 0xff1b;

}  // namespace

/// What a dialog is made of and does: its window, what answers it and its
/// buttons. The dialog object owns it, and the dialog's window owns the
/// object.
// The members are the dialog's own, shared by the helpers above and below.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
class DialogState {
 public:
  explicit DialogState(Application &application) : application_(&application) {}

  Application *application_;
  Window *window_ = nullptr;
  std::optional<std::size_t> cancel_;
  std::optional<std::size_t> default_;
  std::function<void(std::optional<std::size_t>)> on_answer_;
  bool done_ = false;

  /// An answer: closes the window, then, in a later turn, calls the handler.
  void Answer(std::optional<std::size_t> index) {
    if (done_) {
      return;
    }
    done_ = true;
    window_->Close();
    // The handler is copied: the dialog may be gone by the time it runs.
    application_->Post([handler = on_answer_, index] {
      if (handler) {
        handler(index);
      }
    });
  }

  /// Escape, the close button, Super+W or the owner closing: the cancel
  /// button's answer, or none.
  void Escaped() { Answer(cancel_); }

  /// Enter: the default button's answer, or nothing.
  void Entered() {
    if (default_) {
      Answer(default_);
    }
  }

  /// Closes the dialog calling no handler.
  void CloseUnanswered() {
    if (done_) {
      return;
    }
    done_ = true;
    window_->Close();
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

namespace {

// Adds the text, which grows to fill what the buttons leave.
std::expected<void, Error> AddText(Column &column, const std::string &text) {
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
  return {};
}

// Adds the row of buttons, aligned to the end, each answering with its index.
std::expected<void, Error> AddButtons(Column &column,
                                      const std::vector<ButtonSpec> &specs,
                                      DialogState &state) {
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
    button->OnClicked([&state, index] { state.Answer(index); });
    const auto placed = row.Add(std::move(button));
    if (!placed) {
      return std::unexpected(placed.error());
    }
  }
  return {};
}

// Has the window answer for Return, Escape, the close button and Super+W.
void WatchWindow(Window &window, DialogState &state) {
  window.OnClose([&state] {
    state.Escaped();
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
      state.Escaped();
    }
  });
}

// Whether the buttons are one to three of 1 to 64 bytes, with at most one
// cancel and one default.
bool ButtonsFit(const std::vector<ButtonSpec> &buttons) {
  const auto with = [&buttons](ButtonRole role) {
    return std::ranges::count(buttons, role, &ButtonSpec::role);
  };
  if (buttons.empty() || buttons.size() > kMostDialogButtons ||
      with(ButtonRole::kCancel) > 1 || with(ButtonRole::kDefault) > 1) {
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

std::expected<void, Error> DialogMaker::Open(
    Application &application, const std::shared_ptr<Dialog> &dialog,
    std::optional<std::reference_wrapper<Window>> owner,
    const std::string &title, const std::string &text,
    const std::vector<ButtonSpec> &buttons, bool message) {
  if (!ButtonsFit(buttons)) {
    return std::unexpected(Error::kOutOfRange);
  }
  const Size size{.width = kDialogWidth, .height = kDialogHeight};
  WindowSpec spec{.title = title,
                  .size = size,
                  .minimum = size,
                  .resizable = false,
                  .kind = WindowKind::kNormal};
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
  state.cancel_ = IndexOfRole(buttons, ButtonRole::kCancel);
  state.default_ = IndexOfRole(buttons, ButtonRole::kDefault);
  if (message) {
    state.cancel_ = 0;
    state.default_ = 0;
  }
  WatchWindow(window, state);
  const auto card = SetCardContent(window);
  const auto built =
      card ? AddText(card->get(), text).and_then([&] {
        return AddButtons(card->get(), buttons, state);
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
      state.Escaped();
    });
  }
  return {};
}

}  // namespace detail

Dialog::Dialog(Application &application)
    : state_(std::make_shared<detail::DialogState>(application)) {}

Dialog::~Dialog() = default;

void Dialog::Close() { state_->CloseUnanswered(); }

void Dialog::Raise() {
  if (!state_->done_) {
    Ignore(state_->window_->Raise());
  }
}

DialogHandle Dialog::Handle() { return DialogHandle(weak_from_this()); }

bool DialogHandle::Raise() const {
  const auto dialog = dialog_.lock();
  if (!dialog || dialog->state_->done_) {
    return false;
  }
  dialog->Raise();
  return true;
}

void DialogHandle::Close() const {
  if (const auto dialog = dialog_.lock()) {
    dialog->Close();
  }
}

bool DialogHandle::IsOpen() const {
  const auto dialog = dialog_.lock();
  return dialog && !dialog->state_->done_;
}

void Dialog::SetAnswerHandler(
    std::function<void(std::optional<std::size_t>)> handler) {
  state_->on_answer_ = std::move(handler);
}

std::expected<std::reference_wrapper<MessageDialog>, Error> MessageDialog::Show(
    Application &application,
    std::optional<std::reference_wrapper<Window>> owner,
    const std::string &title, const std::string &text, std::string button) {
  const std::shared_ptr<MessageDialog> dialog(new MessageDialog(application));
  const auto opened = detail::DialogMaker::Open(
      application, dialog, owner, title, text,
      {{.title = std::move(button), .role = ButtonRole::kCancel}}, true);
  if (!opened) {
    return std::unexpected(opened.error());
  }
  return std::ref(*dialog);
}

void MessageDialog::OnDismissed(std::function<void()> handler) {
  SetAnswerHandler(
      [handler = std::move(handler)](std::optional<std::size_t> /*index*/) {
        if (handler) {
          handler();
        }
      });
}

}  // namespace solibre::toolkit
