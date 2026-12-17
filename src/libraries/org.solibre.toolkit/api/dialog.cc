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
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>

#include "core/looks.h"
#include "core_access.h"
#include "window_node.h"

namespace solibre::toolkit {

namespace detail {

namespace {

constexpr std::uint32_t kReturn = 0xff0d;
constexpr std::uint32_t kKeypadEnter = 0xff8d;
constexpr std::uint32_t kEscape = 0xff1b;

// What a toolkit call gave, dropped: the values a dialog sets are its own, and
// a build that fails is found by the first call that must succeed.
template <typename T>
void Ignore(const std::expected<T, Error> & /*result*/) {}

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
  std::size_t buttons_ = 0;
  std::function<void(std::size_t)> on_answer_;
  bool done_ = false;

  /// An answer: closes the window, then, in a later turn, calls the handler.
  void Answer(std::size_t index) {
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

  /// Escape, the close button or Super+W: the cancel button's answer, or
  /// nothing.
  void Escaped() {
    if (cancel_) {
      Answer(*cancel_);
    }
  }

  /// Closes the dialog unanswered.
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

// Makes `window`'s content a column with a card's padding and gap, its
// children stretched, and gives the column.
std::expected<std::reference_wrapper<Column>, Error> CardContent(
    Window &window) {
  const auto content = window.SetContent(std::make_unique<Column>());
  if (!content) {
    return std::unexpected(content.error());
  }
  Column &column = content->get();
  Ignore(column.SetPadding(Metric::Role(std::string(kDialogPadding))));
  Ignore(column.SetGap(Metric::Role(std::string(kDialogGap))));
  Ignore(column.SetAlign(Align::kStretch));
  return std::ref(column);
}

// Adds the text, which grows to fill what the buttons leave.
std::expected<void, Error> AddText(Column &column, const std::string &text) {
  auto label = std::make_unique<Label>(text);
  Ignore(label->SetFont(std::string(kDialogFont)));
  Ignore(label->SetWrap(Wrap::kWords));
  Ignore(label->SetGrow(1));
  const auto added = column.Add(std::move(label));
  if (!added) {
    return std::unexpected(added.error());
  }
  return {};
}

// Adds the row of buttons, aligned to the end, each answering with its index.
std::expected<void, Error> AddButtons(Column &column,
                                      const std::vector<std::string> &texts,
                                      DialogState &state) {
  auto added = column.Add(std::make_unique<Row>());
  if (!added) {
    return std::unexpected(added.error());
  }
  Row &row = added->get();
  Ignore(row.SetJustify(Justify::kEnd));
  Ignore(row.SetGap(Metric::Role(std::string(kDialogGap))));
  for (std::size_t index = 0; index < texts.size(); ++index) {
    auto button = std::make_unique<Button>(texts[index]);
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
      state.Answer(state.buttons_ - 1);
    } else if (key.keysym == kEscape) {
      state.Escaped();
    }
  });
}

bool ButtonsFit(const std::vector<std::string> &buttons,
                std::optional<std::size_t> cancel) {
  if (buttons.empty() || buttons.size() > kMostDialogButtons ||
      (cancel && *cancel >= buttons.size())) {
    return false;
  }
  return std::ranges::all_of(buttons, [](const std::string &text) {
    return !text.empty() && text.size() <= kMostButtonBytes;
  });
}

}  // namespace

/// Makes and shows the dialogs, which only it may construct.
struct DialogMaker {
  // Shows a dialog of `D` and gives it, as `PromptDialog::Show` says.
  template <typename D>
  static std::expected<std::reference_wrapper<D>, Error> Show(
      Application &application, Window *owner, std::string title,
      const std::string &text, const std::vector<std::string> &buttons,
      std::optional<std::size_t> cancel) {
    if (!ButtonsFit(buttons, cancel)) {
      return std::unexpected(Error::kOutOfRange);
    }
    const Size size{kDialogWidth, kDialogHeight};
    auto made = application.CreateWindow(std::move(title), size,
                                         {.resizable = false, .minimum = size});
    if (!made) {
      return std::unexpected(made.error());
    }
    Window &window = made->get();
    const std::shared_ptr<D> dialog(new D(application));
    DialogState &state = dialog->State();
    state.window_ = &window;
    state.cancel_ = cancel;
    state.buttons_ = buttons.size();
    WatchWindow(window, state);
    const auto column = CardContent(window);
    const auto built =
        column ? AddText(column->get(), text).and_then([&] {
          return AddButtons(column->get(), buttons, state);
        })
               : std::expected<void, Error>(std::unexpected(column.error()));
    if (!built) {
      // Nothing was sent of the window yet: it closes unseen.
      window.Close();
      return std::unexpected(built.error());
    }
    CoreAccess::NodeOf(window).Hold(dialog);
    if (owner != nullptr) {
      // The dialog closes unanswered when its owner does, whichever way.
      CoreAccess::NodeOf(*owner).OnClosing(
          dialog, [&state] { state.CloseUnanswered(); });
    }
    return std::ref(*dialog);
  }
};

}  // namespace detail

Dialog::Dialog(Application &application)
    : state_(std::make_shared<detail::DialogState>(application)) {}

Dialog::~Dialog() = default;

void Dialog::Close() { state_->CloseUnanswered(); }

void Dialog::Raise() {
  [[maybe_unused]] const auto raised = state_->window_->Raise();
}

std::expected<std::reference_wrapper<PromptDialog>, Error> PromptDialog::Show(
    Application &application, Window *owner, std::string title,
    const std::string &text, const std::vector<std::string> &buttons,
    std::optional<std::size_t> cancel) {
  return detail::DialogMaker::Show<PromptDialog>(
      application, owner, std::move(title), text, buttons, cancel);
}

void PromptDialog::OnAnswered(std::function<void(std::size_t index)> handler) {
  State().on_answer_ = std::move(handler);
}

std::expected<std::reference_wrapper<MessageDialog>, Error> MessageDialog::Show(
    Application &application, Window *owner, std::string title,
    const std::string &text, std::string button) {
  return detail::DialogMaker::Show<MessageDialog>(
      application, owner, std::move(title), text, {std::move(button)}, 0);
}

void MessageDialog::OnDismissed(std::function<void()> handler) {
  State().on_answer_ = [handler = std::move(handler)](std::size_t /*index*/) {
    if (handler) {
      handler();
    }
  };
}

}  // namespace solibre::toolkit
