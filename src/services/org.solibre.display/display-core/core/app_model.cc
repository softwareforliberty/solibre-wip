#include "app_model.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "document_format.h"
#include "scene/menus.h"

namespace solibre::display {

std::optional<std::size_t> AppModel::Opener(DocumentFormat format) const {
  for (std::size_t index = 0; index < apps_.Size(); ++index) {
    if (apps_.At(index).opens.Has(format)) {
      return index;
    }
  }
  return std::nullopt;
}

Activation AppModel::Activate(std::size_t index, std::size_t windows,
                              bool at_app_limit) const {
  switch (runs_.at(index).run) {
    case Run::kStopped:
      return at_app_limit ? Activation::kAtLimit : Activation::kStart;
    case Run::kPending:
      return Activation::kNothing;
    case Run::kStarting:
      return windows > 0 ? Activation::kRaise : Activation::kNothing;
    case Run::kRunning:
      break;
  }
  return windows > 0 ? Activation::kRaise : Activation::kReopen;
}

void AppModel::StartSent(std::size_t index) {
  Slot &slot = runs_.at(index);
  if (slot.run == Run::kStopped) {
    slot.run = Run::kPending;
  }
}

void AppModel::Started(std::size_t index, std::int32_t pid) {
  Slot &slot = runs_.at(index);
  if (slot.run == Run::kPending) {
    slot.run = Run::kStarting;
    slot.pid = pid;
  }
}

void AppModel::StartFailed(std::size_t index) {
  Slot &slot = runs_.at(index);
  if (slot.run == Run::kPending) {
    slot = Slot{};
  }
}

std::optional<std::size_t> AppModel::Ended(std::int32_t pid) {
  for (std::size_t index = 0; index < runs_.size(); ++index) {
    Slot &slot = runs_[index];
    if (Running(index) && slot.pid == pid) {
      slot = Slot{};
      return index;
    }
  }
  return std::nullopt;
}

void AppModel::WindowShown(std::size_t index) {
  Slot &slot = runs_.at(index);
  if (slot.run == Run::kStarting) {
    slot.run = Run::kRunning;
  }
}

bool AppModel::Running(std::size_t index) const {
  const Run run = runs_.at(index).run;
  return run == Run::kStarting || run == Run::kRunning;
}

std::int32_t AppModel::Pid(std::size_t index) const {
  return runs_.at(index).pid;
}

std::vector<std::int32_t> AppModel::Pids() const {
  std::vector<std::int32_t> pids;
  for (std::size_t index = 0; index < runs_.size(); ++index) {
    if (Running(index)) {
      pids.push_back(runs_[index].pid);
    }
  }
  return pids;
}

QuitAction AppModel::Quit(std::size_t index, bool responsive) const {
  if (!Running(index)) {
    return QuitAction::kNothing;
  }
  return responsive ? QuitAction::kQuit : QuitAction::kForceQuit;
}

const scene::AppMenus &AppModel::Menus(std::size_t index) const {
  return runs_.at(index).menus;
}

void AppModel::SetMenus(std::size_t index, scene::AppMenus menus) {
  Slot &slot = runs_.at(index);
  slot.shortcuts.Begin();
  for (const scene::MenuSpec &menu : menus.Menus()) {
    slot.shortcuts.Add(menu.items);
  }
  slot.shortcuts.End();
  slot.menus = std::move(menus);
}

const MenuShortcuts &AppModel::Shortcuts(std::size_t index) const {
  return runs_.at(index).shortcuts;
}

AppsView AppModel::Snapshot(std::span<const AppFacts> facts) const {
  AppsView view;
  view.apps.reserve(runs_.size());
  for (std::size_t index = 0; index < runs_.size(); ++index) {
    const Slot &slot = runs_[index];
    const AppFacts given = index < facts.size() ? facts[index] : AppFacts{};
    AppView app;
    app.windows = given.windows;
    app.pid = slot.pid;
    app.focused = focused_ == index;
    switch (slot.run) {
      case Run::kStopped:
        app.state = RunState::kStopped;
        break;
      case Run::kPending:
        app.state = RunState::kPending;
        break;
      case Run::kStarting:
        app.state = RunState::kStarting;
        break;
      case Run::kRunning:
        app.state = given.not_responding ? RunState::kNotResponding
                                         : RunState::kRunning;
        break;
    }
    view.apps.push_back(app);
  }
  view.focused.app = focused_;
  if (focused_) {
    view.focused.menus = runs_.at(*focused_).menus;
  }
  return view;
}

}  // namespace solibre::display
