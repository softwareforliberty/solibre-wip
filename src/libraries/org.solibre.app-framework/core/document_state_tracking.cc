// How a document follows its file (file-tracking R8 to R13): watched, moved,
// deleted and located before each save. Pure.
#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "document_state.h"
#include "document_titles.h"

namespace solibre::appframework::detail {

namespace {

using Kind = Effect::Kind;

}  // namespace

void DocumentState::Tracked(DocId doc, bool tracked) {
  if (OpenDocument *document = FindDocument(doc)) {
    document->tracked = tracked && !document->path.empty();
  }
}

Effects DocumentState::Moved(DocId doc, const std::string &path,
                             bool in_trash) {
  OpenDocument *document = FindDocument(doc);
  if (document == nullptr || !document->tracked) {
    return {};
  }
  // R13: a file in the Trash is as good as deleted.
  return in_trash ? Deleted(doc) : Follow(*document, path);
}

// R11: the document stays, edited, with its last path, which its Save then
// offers as the start of a Save As.
Effects DocumentState::Deleted(DocId doc) {
  OpenDocument *document = FindDocument(doc);
  if (document == nullptr || !document->tracked) {
    return {};
  }
  Effects effects;
  // R17: a Changed alert showing closes as Keep As-Is, which a deletion
  // includes; R35: a waiting one is dropped, and a reload not yet read is.
  if (const auto alert = ChangedAlertOf(doc)) {
    effects.push_back(CloseDialog(*alert));
  }
  document->pending_changed = false;
  std::erase_if(waits_, [doc](const Wait &each) {
    return each.doc == doc && each.action == Wait::Action::kReload;
  });
  std::erase_if(locating_, [doc](const Wait &each) {
    return each.doc == doc && each.action == Wait::Action::kReload;
  });
  const Effects unwatch = UnwatchBeforeRemoval(doc);
  effects.insert(effects.end(), unwatch.begin(), unwatch.end());
  const std::string before = Title(doc);
  document->tracked = false;
  document->deleted = true;
  document->edited = true;
  if (before != Title(doc)) {
    effects.push_back(Retitled(doc, Title(doc)));
  }
  Effect drop;
  drop.kind = Kind::kRecentDrop;
  drop.doc = doc;
  drop.path = document->path;
  effects.push_back(std::move(drop));
  return effects;
}

// R14, R17: the alert shows, edited or not, and shows once.
Effects DocumentState::Changed(DocId doc) {
  OpenDocument *document = FindDocument(doc);
  if (document == nullptr || !document->tracked || ChangedAlertOf(doc) ||
      ReloadStarting(doc)) {
    return {};
  }
  if (std::ranges::find(reading_, doc) != reading_.end()) {
    // The read may have missed it: show the alert once the read ends (R35).
    document->pending_changed = true;
    return {};
  }
  // R35: a save in progress drops it, since the file will then hold the
  // document; another dialog of the document, or a wait, holds it back.
  if (SaveInProgress(doc)) {
    return {};
  }
  if (DocumentBusy(doc)) {
    document->pending_changed = true;
    return {};
  }
  Effect alert = ShowAlert(AlertKind::kChanged,
                           NameOf(document->path, document->untitled), 0, doc);
  alert.changed_flags = document->edited ? kChangedEdited : 0;
  return {std::move(alert)};
}

bool DocumentState::SaveInProgress(DocId doc) const {
  const auto saves = [doc](const Wait &each) {
    return each.doc == doc && each.action == Wait::Action::kSave;
  };
  return std::ranges::any_of(
             writes_, [doc](const Pending &each) { return each.doc == doc; }) ||
         std::ranges::any_of(waits_, saves) ||
         std::ranges::any_of(locating_, saves);
}

bool DocumentState::DocumentBusy(DocId doc) const {
  return DialogOf(doc) || Waiting(doc) || quitting_ || quit_held_ ||
         std::ranges::find(after_save_, doc) != after_save_.end() ||
         std::ranges::any_of(
             locating_, [doc](const Wait &each) { return each.doc == doc; });
}

Effects DocumentState::KeepAsIs(DocId doc) {
  OpenDocument *document = FindDocument(doc);
  if (document == nullptr || document->edited) {
    return {};
  }
  document->edited = true;
  return {Retitled(doc, Title(doc))};
}

std::optional<DialogId> DocumentState::ChangedAlertOf(DocId doc) const {
  const auto found =
      std::ranges::find_if(dialogs_, [doc](const ShownDialog &each) {
        return each.doc == doc && each.kind == ShownDialog::Kind::kAlert &&
               each.alert == AlertKind::kChanged;
      });
  if (found == dialogs_.end()) {
    return std::nullopt;
  }
  return found->id;
}

// R10: ask where the file is, then go on with `action` once `Located` says.
Effects DocumentState::Locate(DocId doc, Wait::Action action) {
  locating_.push_back({.doc = doc, .action = action});
  Effect locate;
  locate.kind = Kind::kLocate;
  locate.doc = doc;
  return {locate};
}

Effects DocumentState::Located(DocId doc, const Location &where) {
  OpenDocument *document = FindDocument(doc);
  if (document == nullptr) {
    return {};
  }
  Effects effects;
  if (document->tracked) {
    // R7, R13: no name left, or one in the Trash, is a deletion.
    effects = where.path && !where.in_trash ? Follow(*document, *where.path)
                                            : Deleted(doc);
  }
  const auto waiting = std::ranges::find_if(
      locating_, [doc](const Wait &each) { return each.doc == doc; });
  if (waiting == locating_.end()) {
    return effects;
  }
  const Wait::Action action = waiting->action;
  locating_.erase(waiting);
  const Effects next = LocatedThen(doc, action);
  effects.insert(effects.end(), next.begin(), next.end());
  return effects;
}

Effects DocumentState::LocatedThen(DocId doc, Wait::Action action) {
  switch (action) {
    case Wait::Action::kSave:
      return SaveLocated(doc);
    case Wait::Action::kReload:
      return ReadFile(doc);
    case Wait::Action::kSaveAs:
    case Wait::Action::kClose:
    case Wait::Action::kQuit:
      break;
  }
  return SaveAsLocated(doc);
}

// R15: the file is read where it now is; a file with no name left reads
// nothing (R10), the document being as R11 says.
Effects DocumentState::ReadFile(DocId doc) {
  const OpenDocument *document = Find(doc);
  if (document == nullptr || !document->tracked) {
    return {};
  }
  reading_.push_back(doc);
  Effect read;
  read.kind = Kind::kReload;
  read.doc = doc;
  read.path = document->path;
  return {read};
}

// R35: a Changed that comes between a reload's press and its read is dropped,
// the read taking what the file holds.
bool DocumentState::ReloadStarting(DocId doc) const {
  const auto reloads = [doc](const Wait &each) {
    return each.doc == doc && each.action == Wait::Action::kReload;
  };
  return std::ranges::any_of(waits_, reloads) ||
         std::ranges::any_of(locating_, reloads);
}

// R9: the document's path becomes `path`, its title the new name's, edited as
// it was, and its recent entry follows.
Effects DocumentState::Follow(OpenDocument &document,
                              const std::string &path) const {
  if (path == document.path) {
    return {};
  }
  Effect moved;
  moved.kind = Kind::kRecentMove;
  moved.doc = document.id;
  moved.previous = document.path;
  moved.path = path;
  const std::string before = Title(document.id);
  document.path = path;
  Effects effects;
  const std::string after = Title(document.id);
  if (before != after) {
    effects.push_back(Retitled(document.id, after));
  }
  effects.push_back(std::move(moved));
  return effects;
}

Effects DocumentState::UnwatchBeforeRemoval(DocId doc) const {
  const OpenDocument *document = Find(doc);
  if (document == nullptr || !document->tracked) {
    return {};
  }
  Effect effect;
  effect.kind = Kind::kUnwatch;
  effect.doc = doc;
  return {effect};
}

Effect DocumentState::WatchOf(const OpenDocument &document) {
  Effect effect;
  effect.kind = Kind::kWatch;
  effect.doc = document.id;
  effect.path = document.path;
  effect.file = document.file;
  return effect;
}

Effect DocumentState::FollowOf(const OpenDocument &document) {
  Effect effect;
  effect.kind = Kind::kFollow;
  effect.doc = document.id;
  effect.path = document.path;
  return effect;
}

Effect DocumentState::RecentAddOf(const OpenDocument &document) {
  Effect effect;
  effect.kind = Kind::kRecentAdd;
  effect.doc = document.id;
  effect.path = document.path;
  return effect;
}

}  // namespace solibre::appframework::detail
