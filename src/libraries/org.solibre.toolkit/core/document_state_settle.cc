#include <algorithm>
#include <utility>

#include "document_state.h"
// jscpd:ignore-start (a copy of Text Editor's code, until the shared-file-parts
// adoption run makes Text Editor use this one)

namespace solibre::toolkit::detail {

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
  waits_.push_back({doc, action});
  Effect effect;
  effect.kind = Kind::kSettle;
  effect.doc = doc;
  return effect;
}

bool DocumentState::Waiting(DocId doc) const {
  return std::ranges::any_of(
      waits_, [doc](const Wait &each) { return each.doc == doc; });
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
  } else if (done) {
    switch (action) {
      case Action::kSave:
        effects = SaveNow(doc);
        break;
      case Action::kSaveAs:
        effects = SaveAsNow(doc);
        break;
      case Action::kClose:
        effects = CloseNow(doc);
        break;
      case Action::kQuit:
        break;
    }
  }
  for (Effect &effect : ReleaseHeldQuit()) {
    effects.push_back(std::move(effect));
  }
  return effects;
}

Effects DocumentState::ReleaseHeldQuit() {
  if (!quit_held_ || !waits_.empty()) {
    return {};
  }
  quit_held_ = false;
  return Quit();
}

}  // namespace solibre::toolkit::detail
// jscpd:ignore-end
