#include "settings_window.h"

#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/switch.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>

#include "ignore.h"

namespace solibre::systemsettings {

namespace {

// The window's title and size, and the switch's text: the spec's Settings
// window, in logical units.
constexpr std::string_view kTitle = "System Settings";
constexpr std::string_view kSwitchText = "Dark mode";
constexpr toolkit::Size kWindowSize{400, 72};
constexpr std::string_view kNotPermitted =
    "not permitted to change the variant";

bool IsDark(toolkit::Variant variant) {
  return variant == toolkit::Variant::kDark;
}

}  // namespace

SettingsWindow::SettingsWindow(toolkit::Application &application, Say say)
    : application_(&application), say_(std::move(say)) {
  application_->OnVariant([this](toolkit::Variant variant) {
    if (toggle_ != nullptr) {
      Ignore(toggle_->SetOn(IsDark(variant)));
    }
  });
}

SettingsWindow::~SettingsWindow() {
  application_->OnVariant({});
  if (toggle_ != nullptr) {
    toggle_->OnFlipped({});
    window_->OnClose({});
  }
}

bool SettingsWindow::Show() {
  if (toggle_ != nullptr) {
    return true;
  }
  auto made =
      application_->CreateWindow(std::string(kTitle), kWindowSize, kWindowSize,
                                 /*resizable=*/false);
  if (!made) {
    return false;
  }
  toolkit::Window &window = made->get();
  const auto content = window.SetContent(std::make_unique<toolkit::Column>());
  if (!content) {
    window.Close();
    return false;
  }
  toolkit::Column &column = content->get();
  Ignore(column.SetPadding(toolkit::Metric::Role("card.padding")));
  Ignore(column.SetAlign(toolkit::Align::kStretch));
  const auto added =
      column.Add(std::make_unique<toolkit::Switch>(std::string(kSwitchText)));
  if (!added) {
    window.Close();
    return false;
  }
  window_ = &window;
  toggle_ = &added->get();
  toggle_->OnFlipped([this](bool on) { Flipped(on); });
  // The window and its switch go at the end of the turn that closes it.
  window.OnClose([this] {
    toggle_ = nullptr;
    window_ = nullptr;
    return true;
  });
  ShowCurrentVariant();
  return true;
}

void SettingsWindow::ShowCurrentVariant() {
  Ignore(toggle_->SetOn(IsDark(application_->CurrentVariant())));
}

void SettingsWindow::Flipped(bool on) {
  const auto asked = application_->SetVariant(on ? toolkit::Variant::kDark
                                                 : toolkit::Variant::kLight);
  if (asked) {
    return;
  }
  if (asked.error() == toolkit::Error::kNotPermitted) {
    say_(std::string(kLinePrefix) + std::string(kNotPermitted));
  }
  ShowCurrentVariant();
}

}  // namespace solibre::systemsettings
