// The progress dialog: the dialog frame with a progress bar between the text
// and the button (basic-widgets R35 to R39).
// jscpd:ignore-start (each file names the headers it uses, as the include
// check asks)
#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/dialog.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/progress_bar.h>
#include <solibre/toolkit/progress_dialog.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

#include "dialog_frame.h"

namespace solibre::toolkit {

namespace {

// The window's height in units with neither a button nor a percentage.
constexpr int kProgressDialogHeight = 130;
// What the button's row adds: the card's gap and the button.
constexpr int kButtonRowHeight = 48;
// The bar's height, without a percentage.
constexpr int kBarHeight = 6;
// What the percentage adds: its label's line of 20, over the bar's 6.
constexpr int kPercentageExtraHeight = 14;
// The one button's place in the row.
constexpr std::size_t kCancelButton = 0;

// The bar of `options`, or the refusal of its value or its places.
std::expected<std::unique_ptr<ProgressBar>, Error> MakeBar(
    const ProgressDialogOptions &options) {
  auto bar = std::make_unique<ProgressBar>();
  const auto made = bar->SetValue(options.value).and_then([&] {
    if (!options.percentage_places) {
      return bar->SetHeight(Length::Units(kBarHeight));
    }
    return bar->SetPercentagePlaces(*options.percentage_places).and_then([&] {
      return bar->SetPercentageShown(true);
    });
  });
  if (!made) {
    return std::unexpected(made.error());
  }
  return bar;
}

}  // namespace

std::expected<std::reference_wrapper<ProgressDialog>, Error>
ProgressDialog::Show(Application &application,
                     std::optional<std::reference_wrapper<Window>> owner,
                     const std::string &title, const std::string &text,
                     const ProgressDialogOptions &options) {
  const std::shared_ptr<ProgressDialog> dialog(new ProgressDialog(application));
  auto bar = MakeBar(options);
  if (!bar) {
    return std::unexpected(bar.error());
  }
  dialog->bar_ = bar->get();
  detail::DialogShape shape;
  shape.content = *std::move(bar);
  shape.may_be_buttonless = true;
  shape.height = kProgressDialogHeight;
  shape.close_button = options.closeable;
  if (options.percentage_places) {
    shape.height += kPercentageExtraHeight;
  }
  if (options.cancel_title) {
    shape.buttons = {
        {.title = *options.cancel_title, .role = ButtonRole::kCancel}};
    shape.height += kButtonRowHeight;
  }
  return detail::DialogFrame::Open(application, dialog, owner, title, text,
                                   std::move(shape))
      .transform([&] {
        // The state is the dialog's own, so the dialog outlives it.
        ProgressDialog *made = dialog.get();
        detail::DialogFrame::State(*dialog).on_button_ =
            [made](std::size_t /*index*/) { made->Canceled(); };
        detail::DialogFrame::State(*dialog).on_way_out_ =
            [made, closeable = options.closeable,
             has_cancel =
                 options.cancel_title.has_value()](detail::WayOut way) {
              if (way == detail::WayOut::kEscape) {
                if (has_cancel) {
                  made->Canceled();
                } else if (closeable) {
                  made->Closed();
                }
              } else if (closeable || way == detail::WayOut::kOwnerClosed) {
                made->Closed();
              }
            };
        return std::ref(*dialog);
      });
}

std::expected<void, Error> ProgressDialog::SetText(std::string text) {
  return detail::DialogFrame::State(*this).SetText(std::move(text));
}

std::expected<void, Error> ProgressDialog::SetValue(
    std::optional<double> value) {
  return bar_->SetValue(value);
}

void ProgressDialog::OnCanceled(std::function<void()> handler) {
  on_canceled_ = std::move(handler);
}

void ProgressDialog::OnClosed(std::function<void()> handler) {
  on_closed_ = std::move(handler);
}

void ProgressDialog::Closed() {
  detail::DialogFrame::State(*this).Finish([handler = on_closed_] {
    if (handler) {
      handler();
    }
  });
}

void ProgressDialog::Canceled() {
  if (canceled_) {
    return;
  }
  canceled_ = true;
  detail::DialogState &state = detail::DialogFrame::State(*this);
  state.EnableButton(kCancelButton, false);
  // The handler is copied: the dialog may be gone by the time it runs.
  state.application_->Post([handler = on_canceled_] {
    if (handler) {
      handler();
    }
  });
}

}  // namespace solibre::toolkit
