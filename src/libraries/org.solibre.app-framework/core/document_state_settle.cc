#include <algorithm>
#include <utility>

#include "document_state.h"

namespace solibre::appframework::detail {

namespace {

using Kind = Effect::Kind;
}  // namespace

Effects DocumentState::EndedQuitWait() {
  const bool quit_waits = std::ranges::any_of(waits_, [](const Wait &each) {
    return each.action == Wait::Action::kQuit;
  });
  if (quit_waits) {
    return {};
  }
  // The quit's last settle: it goes on when none of them failed.
  const bool dropped = std::exchange(quit_dropped_, false);
  return dropped ? Effects{} : QuitNow();
}

Effect DocumentState::BeginWait(DocId doc, Wait::Action action) {
  waits_.push_back({.doc = doc, .action = action});
  Effect effect;
  effect.kind = Kind::kSettle;
  effect.doc = doc;
  return effect;
}

bool DocumentState::Waiting(DocId doc) const {
  return std::ranges::any_of(
             waits_, [doc](const Wait &each) { return each.doc == doc; }) ||
         std::ranges::find(reading_, doc) != reading_.end();
}

Effects DocumentState::Settled(DocId doc, bool done) {
  using Action = Wait::Action;
  const auto found = std::ranges::find_if(
      waits_, [doc](const Wait &each) { return each.doc == doc; });
  if (found == waits_.end()) {
    return {};
  }
  const Action action = found->action;
  waits_.erase(found);
  Effects effects;
  if (action == Action::kQuit) {
    quit_dropped_ = quit_dropped_ || !done;
    effects = EndedQuitWait();
  } else if (!done && action == Action::kReload) {
    // R15: a reload whose edit won't settle is as after Keep As-Is.
    effects = KeepAsIs(doc);
  } else if (done) {
    effects = SettledDone(doc, action);
  }
  ReleaseChanged(doc, effects);
  for (Effect &effect : ReleaseHeldQuit()) {
    effects.push_back(std::move(effect));
  }
  return effects;
}

Effects DocumentState::SettledDone(DocId doc, Wait::Action action) {
  switch (action) {
    case Wait::Action::kSave:
      return SaveNow(doc);
    case Wait::Action::kSaveAs:
      return SaveAsNow(doc);
    case Wait::Action::kClose:
      return CloseNow(doc);
    case Wait::Action::kReload:
      return Locate(doc, Wait::Action::kReload);
    case Wait::Action::kQuit:
      break;
  }
  return {};
}

Effects DocumentState::ReleaseHeldQuit() {
  if (!quit_held_ || !waits_.empty()) {
    return {};
  }
  quit_held_ = false;
  return Quit();
}

}  // namespace solibre::appframework::detail
