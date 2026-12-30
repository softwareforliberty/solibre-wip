#include "view_menu.h"

// jscpd:ignore-start (a source names the headers it uses, as its header does)
#include <cstdint>
#include <utility>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/menu.h>
#include <solibre/toolkit/status_bar.h>
// jscpd:ignore-end

namespace solibre::texteditor {

ViewMenu::Follower &ViewMenu::Follower::operator=(Follower &&other) noexcept {
  if (this != &other) {
    Leave();
    menu_ = std::exchange(other.menu_, nullptr);
    id_ = other.id_;
  }
  return *this;
}

void ViewMenu::Follower::Leave() {
  if (menu_ != nullptr) {
    menu_->Forget(id_);
    menu_ = nullptr;
  }
}

ViewMenu::~ViewMenu() {
  if (item_ != nullptr) {
    item_->OnPicked({});
  }
}

void ViewMenu::AddMenu() {
  const auto menu = application_->AddMenu("View");
  if (!menu) {
    return;
  }
  const auto item = menu->get().AddItem("Status Bar");
  if (!item) {
    return;
  }
  item_ = &item->get();
  toolkit::Ignore(item_->SetChecked(shown_));
  item_->OnPicked([this] { Flip(); });
}

ViewMenu::Follower ViewMenu::Follow(toolkit::StatusBar &bar) {
  bar.SetShown(shown_);
  const std::uint64_t id = next_id_++;
  followed_.push_back({.id = id, .bar = &bar});
  return {*this, id};
}

void ViewMenu::Forget(std::uint64_t id) {
  std::erase_if(followed_,
                [id](const Followed &each) { return each.id == id; });
}

void ViewMenu::Flip() {
  shown_ = !shown_;
  toolkit::Ignore(item_->SetChecked(shown_));
  for (const Followed &each : followed_) {
    each.bar->SetShown(shown_);
  }
}

}  // namespace solibre::texteditor
