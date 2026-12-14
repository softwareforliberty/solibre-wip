#include "editor_main.h"

#include <cstddef>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/area_text.h>

#include "browse/core/files_ports.h"
#include "core/document_text.h"
#include "document_window.h"
#include "documents/core/document_ports.h"
#include "documents/document_session.h"

namespace solibre::texteditor {

namespace {

constexpr const char *kAppTitle = "Text Editor";
constexpr const char *kUntitledName = "Untitled.txt";

}  // namespace

EditorMain::EditorMain(toolkit::Application &application,
                       documents::DocumentFiles &files,
                       files::FolderSource &folders, std::string home,
                       std::string icons)
    : application_(&application),
      files_(&files),
      session_(application, files, folders, std::move(home), std::move(icons),
               *this, kAppTitle, kUntitledName) {}

bool EditorMain::Start(bool opening) { return session_.Start(opening); }

// Reads and decodes `path`; the text waits for the document window the
// session may ask for.
documents::OpenResult EditorMain::Read(const std::string &path) {
  auto bytes = files_->Read(path);
  if (!bytes) {
    return bytes.error();
  }
  const auto decoded = Decode(bytes->Bytes());
  if (!decoded) {
    return documents::Unreadable{};
  }
  const documents::FileId file = bytes->file;
  read_ = ReadBytes{std::move(*bytes), decoded->size, decoded->ending};
  return documents::Opened{file};
}

// Makes the document's window, holding the text just read, or none for an
// untitled document.
documents::Shown EditorMain::Show(documents::DocId doc,
                                  const std::string &title, bool untitled,
                                  documents::DocumentEvents events) {
  DocumentWindow::Handlers handlers;
  handlers.on_close_asked = std::move(events.close_asked);
  handlers.on_focused = std::move(events.focused);
  handlers.on_edited = std::move(events.edited);
  handlers.on_refused = std::move(events.refused);
  handlers.on_closed = [this, doc] { windows_.erase(doc); };
  auto window =
      std::make_unique<DocumentWindow>(*application_, std::move(handlers));
  std::string_view text;
  Ending ending = Ending::kLf;
  if (!untitled && read_) {
    text = std::string_view(read_->bytes.data.get(), read_->size);
    ending = read_->ending;
  }
  const DocumentWindow::Opened opened = window->Open(title, text);
  if (opened == DocumentWindow::Opened::kOpened) {
    window->SetEnding(ending);
    windows_[doc] = std::move(window);
    return documents::Shown::kOpened;
  }
  window.reset();
  return opened == DocumentWindow::Opened::kNoMemory
             ? documents::Shown::kNoMemory
             : documents::Shown::kRefused;
}

void EditorMain::Raise(documents::DocId doc) {
  if (const auto found = windows_.find(doc); found != windows_.end()) {
    found->second->Raise();
  }
}

void EditorMain::Retitle(documents::DocId doc, const std::string &title) {
  if (const auto found = windows_.find(doc); found != windows_.end()) {
    found->second->SetTitle(title);
  }
}

void EditorMain::Close(documents::DocId doc) {
  if (const auto found = windows_.find(doc); found != windows_.end()) {
    found->second->Close();
  }
}

// The document's text as it stands, with its file's ending, a chunk at a time.
std::expected<documents::ByteChunks, documents::WriteFailure> EditorMain::Write(
    documents::DocId doc) {
  const auto found = windows_.find(doc);
  if (found == windows_.end()) {
    return std::unexpected(documents::WriteFailure::kGone);
  }
  toolkit::AreaText text = found->second->Text();
  const Encoder encoder(found->second->LineEnding());
  written_.emplace(doc, text);
  return documents::ByteChunks(
      [text = std::move(text), encoder](const documents::ChunkSink &sink) {
        text.ForEachChunk([&sink, &encoder](std::string_view chunk) {
          sink(encoder.Encode(chunk));
        });
      });
}

void EditorMain::Saved(documents::DocId doc) {
  const auto found = windows_.find(doc);
  if (found != windows_.end() && written_ && written_->first == doc) {
    found->second->Saved(std::move(written_->second));
  }
  written_.reset();
}

std::optional<bool> EditorMain::EndDrag(documents::DocId /*doc*/) {
  return std::nullopt;
}

bool EditorMain::New() { return true; }

void EditorMain::Quitting() {}

void EditorMain::Settled() { read_.reset(); }

std::string EditorMain::UnreadableText(int /*reason*/) {
  return "it isn't UTF-8 text";
}

}  // namespace solibre::texteditor
