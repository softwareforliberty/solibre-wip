#include "document_state.h"

#include <algorithm>
#include <expected>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <solibre/app-framework/document_files.h>
#include "document_titles.h"

namespace solibre::appframework::detail {

namespace {

using Kind = Effect::Kind;

// The document of `documents` with the id `doc`, over either constness, or
// null.
template <typename Documents>
auto *FindById(Documents &documents, DocId doc) {
  const auto found = std::ranges::find_if(
      documents, [doc](const OpenDocument &each) { return each.id == doc; });
  return found == documents.end() ? nullptr : &*found;
}

AlertKind AlertOfRefusal(Refusal refusal) {
  switch (refusal) {
    case Refusal::kTooBig:
      return AlertKind::kTooBig;
    case Refusal::kNoMemory:
      return AlertKind::kNoMemory;
    case Refusal::kUnreadable:
      break;
  }
  return AlertKind::kUnreadable;
}

AlertKind AlertOf(const ReadFailure &failure) {
  switch (failure.kind) {
    case ReadFailure::Kind::kNotAFile:
      return AlertKind::kNotAFile;
    case ReadFailure::Kind::kNoMemory:
      return AlertKind::kNoMemory;
    case ReadFailure::Kind::kError:
      break;
  }
  return AlertKind::kOpenFailed;
}

}  // namespace

Effects DocumentState::Start(bool opening) {
  return opening ? Effects{} : ShowUntitled();
}

Effects DocumentState::Reopen() { return ShowUntitled(); }

Effects DocumentState::New() { return ShowUntitled(); }

// A new document with no file, numbered from the lowest number no open
// untitled document has, which has the keyboard focus as it opens.
Effects DocumentState::ShowUntitled() {
  std::vector<int> taken;
  for (const OpenDocument &document : documents_) {
    if (document.path.empty()) {
      taken.push_back(document.untitled);
    }
  }
  OpenDocument document;
  document.id = next_doc_++;
  document.untitled = LowestFreeUntitled(taken);
  documents_.push_back(document);
  recent_.insert(recent_.begin(), document.id);
  Effect effect;
  effect.kind = Kind::kShowDocument;
  effect.doc = document.id;
  effect.name = Title(document.id);
  return {effect};
}

Effects DocumentState::Open(const std::string &path) {
  Effect effect;
  effect.kind = Kind::kRead;
  effect.path = path;
  return {effect};
}

Effects DocumentState::ReadDone(const std::string &path,
                                const OpenResult &result) {
  if (const auto *file = std::get_if<FileId>(&result)) {
    const auto held = std::ranges::find_if(
        documents_,
        [file](const OpenDocument &each) { return each.file == *file; });
    Effect effect;
    if (held != documents_.end()) {
      effect.kind = Kind::kRaiseDocument;
      effect.doc = held->id;
      return {effect};
    }
    OpenDocument document;
    document.id = next_doc_++;
    document.path = path;
    document.file = *file;
    documents_.push_back(document);
    recent_.insert(recent_.begin(), document.id);
    effect.kind = Kind::kShowDocument;
    effect.doc = document.id;
    effect.path = path;
    effect.name = Title(document.id);
    return {effect, WatchOf(document), RecentAddOf(document)};
  }
  return {ShowOpenFailure(result, NameOf(path, 1), 0)};
}

// `result` is a failure or a refusal, not a file's identity.
Effect DocumentState::ShowOpenFailure(const OpenResult &result,
                                      const std::string &name, DocId doc) {
  if (const auto *failure = std::get_if<ReadFailure>(&result)) {
    return ShowAlert(AlertOf(*failure), name, failure->error, doc);
  }
  return ShowAlert(AlertOfRefusal(std::get<Refusal>(result)), name, 0, doc);
}

Effects DocumentState::ContentRefused(DocId doc) {
  const OpenDocument *document = Find(doc);
  if (document == nullptr) {
    return {};
  }
  const std::string name = NameOf(document->path, document->untitled);
  Effects effects = Closed(doc);
  effects.push_back(ShowAlert(AlertKind::kNoMemory, name, 0));
  return effects;
}

void DocumentState::Focused(DocId doc) {
  const auto at = std::ranges::find(recent_, doc);
  if (at != recent_.end()) {
    std::rotate(recent_.begin(), at, at + 1);
  }
}

Effects DocumentState::Edited(DocId doc, bool edited) {
  OpenDocument *document = FindDocument(doc);
  // A document whose file is gone differs from the disk until it is saved
  // (R11).
  if (document == nullptr || document->edited == edited ||
      (document->deleted && !edited)) {
    return {};
  }
  document->edited = edited;
  return {Retitled(doc, Title(doc))};
}

Effect DocumentState::Retitled(DocId doc, std::string title) {
  Effect effect;
  effect.kind = Kind::kRetitle;
  effect.doc = doc;
  effect.name = std::move(title);
  return effect;
}

const OpenDocument *DocumentState::Find(DocId doc) const {
  return FindById(documents_, doc);
}

std::string DocumentState::Title(DocId doc) const {
  const OpenDocument *document = Find(doc);
  return document == nullptr
             ? std::string()
             : TitleOf(document->path, document->untitled, document->edited);
}

std::optional<DocId> DocumentState::FocusedDocument() const {
  if (recent_.empty()) {
    return std::nullopt;
  }
  return recent_.front();
}

MenuState DocumentState::Menu() const {
  const bool any = !documents_.empty();
  return {.close = any, .save = any, .save_as = any};
}

std::vector<DialogId> DocumentState::Alerts() const {
  std::vector<DialogId> shown;
  for (const ShownDialog &dialog : dialogs_) {
    if (dialog.kind == ShownDialog::Kind::kAlert) {
      shown.push_back(dialog.id);
    }
  }
  return shown;
}

std::optional<DialogId> DocumentState::DialogOf(DocId doc) const {
  const auto found =
      std::ranges::find_if(dialogs_, [doc](const ShownDialog &each) {
        return each.doc == doc && each.kind != ShownDialog::Kind::kOpen;
      });
  if (found == dialogs_.end()) {
    return std::nullopt;
  }
  return found->id;
}

std::optional<DialogId> DocumentState::OpenDialog() const {
  const auto found =
      std::ranges::find_if(dialogs_, [](const ShownDialog &each) {
        return each.kind == ShownDialog::Kind::kOpen;
      });
  if (found == dialogs_.end()) {
    return std::nullopt;
  }
  return found->id;
}

Effect DocumentState::ShowAlert(AlertKind kind, const std::string &name,
                                int error, DocId doc) {
  ShownDialog dialog;
  dialog.id = next_dialog_++;
  dialog.kind = ShownDialog::Kind::kAlert;
  dialog.alert = kind;
  dialog.doc = doc;
  dialogs_.push_back(dialog);
  Effect effect;
  effect.kind = Kind::kShowAlert;
  effect.doc = doc;
  effect.dialog = dialog.id;
  effect.alert = kind;
  effect.name = name;
  effect.error = error;
  return effect;
}

// Raises the dialog or alert that already asks about a document.
Effect DocumentState::RaiseDialog(DialogId dialog) {
  Effect effect;
  effect.kind = Kind::kRaiseDialog;
  effect.dialog = dialog;
  return effect;
}

// Closes the dialog or alert, which is forgotten.
Effect DocumentState::CloseDialog(DialogId dialog) {
  std::erase_if(dialogs_, [dialog](const ShownDialog &each) {
    return each.id == dialog;
  });
  Effect effect;
  effect.kind = Kind::kCloseDialog;
  effect.dialog = dialog;
  return effect;
}

DocumentState::ShownDialog *DocumentState::FindDialog(DialogId id) {
  const auto found = std::ranges::find_if(
      dialogs_, [id](const ShownDialog &each) { return each.id == id; });
  return found == dialogs_.end() ? nullptr : &*found;
}

OpenDocument *DocumentState::FindDocument(DocId doc) {
  return FindById(documents_, doc);
}

// Forgets `doc`, which is closed.
void DocumentState::Remove(DocId doc) {
  std::erase_if(documents_,
                [doc](const OpenDocument &each) { return each.id == doc; });
  std::erase(recent_, doc);
  std::erase(after_save_, doc);
  std::erase_if(waits_, [doc](const Wait &each) { return each.doc == doc; });
  std::erase_if(writes_,
                [doc](const Pending &each) { return each.doc == doc; });
}

}  // namespace solibre::appframework::detail
