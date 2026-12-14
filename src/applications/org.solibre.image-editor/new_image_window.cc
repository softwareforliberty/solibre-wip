#include "new_image_window.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/column.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/types.h>

#include "core/new_size.h"
#include "ignore.h"

// The sizes are the spec's New Image window, in logical units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::imageeditor {

namespace {

constexpr toolkit::Size kWindowSize{320, 180};
constexpr std::uint32_t kEscape = 0xff1b;
constexpr int kFieldWidth = 72;

template <typename W, typename C>
W *AddTo(C &parent, std::unique_ptr<W> child) {
  auto placed = parent.Add(std::move(child));
  return placed ? &placed->get() : nullptr;
}

}  // namespace

NewImageWindow::NewImageWindow(toolkit::Application &application,
                               Handlers handlers)
    : application_(&application), handlers_(std::move(handlers)) {}

NewImageWindow::~NewImageWindow() { *alive_ = false; }

bool NewImageWindow::Open() {
  auto made = application_->CreateWindow("New Image", kWindowSize, kWindowSize,
                                         false);
  if (!made) {
    return false;
  }
  window_ = &made->get();
  const std::shared_ptr<bool> alive = alive_;
  window_->OnClose([this, alive] {
    if (*alive) {
      Close();
    }
    return false;
  });
  window_->OnKey([this, alive](const toolkit::Key &key) {
    if (*alive && key.pressed && key.keysym == kEscape) {
      Close();
    }
  });
  auto column = std::make_unique<toolkit::Column>();
  Ignore(column->SetPadding(toolkit::Metric::Role("card.padding")));
  Ignore(column->SetGap(toolkit::Metric::Role("card.gap")));
  const auto add_row = [this, alive, &column](const char *name,
                                              const char *value) {
    auto row = std::make_unique<toolkit::Row>();
    Ignore(row->SetGap(toolkit::Metric::Role("card.gap")));
    Ignore(row->SetAlign(toolkit::Align::kCentre));
    auto label = std::make_unique<toolkit::Label>(name);
    Ignore(label->SetWidth(toolkit::Length::Units(64)));
    Ignore(row->Add(std::move(label)));
    auto field = std::make_unique<toolkit::TextField>();
    Ignore(field->SetMaxLength(4));
    Ignore(field->SetText(value));
    Ignore(field->SetWidth(toolkit::Length::Units(kFieldWidth)));
    field->OnEdited([this, alive](const std::string &) {
      if (*alive) {
        application_->Post([this, alive] {
          if (*alive) {
            Update();
          }
        });
      }
      return std::optional<std::string>();
    });
    field->OnSubmitted([this, alive] {
      if (*alive) {
        Create();
      }
    });
    toolkit::TextField *raw = AddTo(*row, std::move(field));
    Ignore(row->Add(std::make_unique<toolkit::Label>("pixels")));
    Ignore(column->Add(std::move(row)));
    return raw;
  };
  width_ = add_row("Width:", "800");
  height_ = add_row("Height:", "600");
  auto buttons = std::make_unique<toolkit::Row>();
  Ignore(buttons->SetGap(toolkit::Metric::Role("card.gap")));
  Ignore(buttons->SetJustify(toolkit::Justify::kEnd));
  auto cancel = std::make_unique<toolkit::Button>("Cancel");
  cancel->OnClicked([this, alive] {
    if (*alive) {
      Close();
    }
  });
  Ignore(buttons->Add(std::move(cancel)));
  auto create = std::make_unique<toolkit::Button>("Create");
  create->OnClicked([this, alive] {
    if (*alive) {
      Create();
    }
  });
  create_ = AddTo(*buttons, std::move(create));
  Ignore(column->Add(std::move(buttons)));
  Ignore(window_->SetContent(std::move(column)));
  return true;
}

void NewImageWindow::Update() {
  if (create_ == nullptr || width_ == nullptr) {
    return;
  }
  const bool valid =
      ParseSide(width_->Text()).has_value() && ParseSide(height_->Text()).has_value();
  Ignore(create_->SetEnabled(valid));
}

void NewImageWindow::Create() {
  if (width_ == nullptr) {
    return;
  }
  const auto width = ParseSide(width_->Text());
  const auto height = ParseSide(height_->Text());
  if (!width || !height) {
    return;
  }
  Close();
  if (handlers_.on_create) {
    handlers_.on_create(*width, *height);
  }
}

void NewImageWindow::Raise() {
  if (window_ != nullptr) {
    Ignore(window_->Raise());
  }
}

void NewImageWindow::Close() {
  if (window_ == nullptr) {
    return;
  }
  window_->Close();
  window_ = nullptr;
  width_ = nullptr;
  height_ = nullptr;
  create_ = nullptr;
  const std::shared_ptr<bool> alive = alive_;
  application_->Post([this, alive] {
    if (*alive && handlers_.on_closed) {
      handlers_.on_closed();
    }
  });
}

}  // namespace solibre::imageeditor
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
