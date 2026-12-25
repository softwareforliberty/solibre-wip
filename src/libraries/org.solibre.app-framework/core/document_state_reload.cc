// How a document reloads its file and takes what its window refuses
// (file-tracking R15, R33, R35). Pure.
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <solibre/app-framework/document_files.h>
#include "document_state.h"
#include "document_titles.h"

namespace solibre::appframework::detail {

namespace {

void Append(Effects &to, Effects from) {
  for (Effect &effect : from) {
    to.push_back(std::move(effect));
  }
}

}  // namespace

// R15: the document is the file's, or says why not and stays as it was,
// edited.
Effects DocumentState::Reloaded(DocId doc, const OpenResult &result) {
  OpenDocument *document = FindDocument(doc);
  std::erase(reading_, doc);
  if (document == nullptr) {
    return {};
  }
  const std::string before = Title(doc);
  const auto *file = std::get_if<FileId>(&result);
  document->edited = file == nullptr;
  if (file != nullptr) {
    document->file = *file;
  }
  Effects effects;
  if (before != Title(doc)) {
    effects.push_back(Retitled(doc, Title(doc)));
  }
  if (file != nullptr) {
    effects.push_back(FollowOf(*document));
  } else {
    effects.push_back(ShowOpenFailure(
        result, NameOf(document->path, document->untitled), doc));
  }
  ReleaseChanged(doc, effects);
  return effects;
}

// R35: a Changed that waited shows once the document's own dialogs and
// waits are over.
void DocumentState::ReleaseChanged(DocId doc, Effects &effects) {
  OpenDocument *document = FindDocument(doc);
  if (document == nullptr || !document->pending_changed || !document->tracked ||
      DialogOf(doc) || Waiting(doc)) {
    return;
  }
  document->pending_changed = false;
  Append(effects, Changed(doc));
}

void DocumentState::Accepted(DocId doc) {
  if (OpenDocument *document = FindDocument(doc)) {
    document->held = true;
  }
}

// R33: before the window held its content the document closes as an open's
// refusal says; afterwards it stays, as the toolkit left it, and a reload's
// refusal leaves it edited (R15).
Effects DocumentState::Refused(DocId doc, bool of_reload) {
  const OpenDocument *document = Find(doc);
  if (document == nullptr) {
    return {};
  }
  if (!document->held) {
    return ContentRefused(doc);
  }
  Effects effects;
  if (of_reload) {
    effects = KeepAsIs(doc);
  }
  effects.push_back(ShowAlert(AlertKind::kNoMemory,
                              NameOf(document->path, document->untitled), 0,
                              doc));
  return effects;
}

}  // namespace solibre::appframework::detail
