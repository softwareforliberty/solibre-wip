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

namespace solibre::systemsettings {

using toolkit::Ignore;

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
    : application_(&application),
      say_(std::move(say)),
      self_(std::make_shared<SettingsWindow *>(this)) {
  application_->OnVariant([self = self_](toolkit::Variant variant) {
    SettingsWindow *const window = *self;
    if (window != nullptr && window->toggle_ != nullptr) {
      Ignore(window->toggle_->SetOn(IsDark(variant)));
    }
  });
}

SettingsWindow::~SettingsWindow() {
  // No toolkit calls: the window and its switch may be freed already, as when
  // the desktop quits the app. A handler that runs later finds this null.
  *self_ = nullptr;
  application_->OnVariant({});
}

bool SettingsWindow::Show() {
  if (toggle_ != nullptr) {
    return true;
  }
  auto made =
      application_->CreateWindow(std::string(kTitle), kWindowSize,
                                 {.resizable = false, .minimum = kWindowSize});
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
  toggle_->OnFlipped([self = self_](bool on) {
    if (SettingsWindow *const window = *self; window != nullptr) {
      window->Flipped(on);
    }
  });
  // The window and its switch go at the end of the turn that closes it.
  window.OnClose([self = self_] {
    if (SettingsWindow *const window = *self; window != nullptr) {
      window->toggle_ = nullptr;
      window->window_ = nullptr;
    }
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
    say_(std::string(kName) + ": " + std::string(kNotPermitted));
  }
  ShowCurrentVariant();
}

}  // namespace solibre::systemsettings
