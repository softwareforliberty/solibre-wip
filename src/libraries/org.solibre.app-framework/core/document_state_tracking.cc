// How a document follows its file (file-tracking R8 to R13): watched, moved,
// deleted and located before each save. Pure.
#include <algorithm>
#include <string>
#include <utility>

#include "document_state.h"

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
  Effects effects = UnwatchBeforeRemoval(doc);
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

// R10: ask where the file is, then go on with `action` once `Located` says.
Effects DocumentState::Locate(DocId doc, Wait::Action action) {
  locating_.push_back({doc, action});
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
  const Effects next =
      action == Wait::Action::kSave ? SaveLocated(doc) : SaveAsLocated(doc);
  effects.insert(effects.end(), next.begin(), next.end());
  return effects;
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
