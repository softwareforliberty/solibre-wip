#include "image_main.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/color_picker.h>

#include "core/zoom.h"
#include "documents/core/document_ports.h"
#include "documents/document_session.h"
#include "ignore.h"
#include "image_codec.h"

namespace solibre::imageeditor {

namespace {

constexpr const char *kAppTitle = "Image Editor";
constexpr const char *kUntitledName = "Untitled.png";
constexpr int kDefaultWidth = 800;
constexpr int kDefaultHeight = 600;

struct ZoomItem {
  Zoom zoom;
  const char *title;
  const char *shortcut;
};

constexpr std::array<ZoomItem, 4> kZooms{{
    {Zoom::k100, "100%", "Super+1"},
    {Zoom::k200, "200%", "Super+2"},
    {Zoom::k400, "400%", "Super+3"},
    {Zoom::k800, "800%", "Super+4"},
}};

}  // namespace

ImageMain::ImageMain(toolkit::Application &application,
                     documents::DocumentFiles &files,
                     files::FolderSource &folders, std::string home,
                     std::string icons)
    : application_(&application),
      files_(&files),
      session_(application, files, folders, std::move(home), std::move(icons),
               *this, kAppTitle, kUntitledName) {}

bool ImageMain::Start(bool opening) {
  if (!session_.Start(opening)) {
    return false;
  }
  return BuildMenus();
}

bool ImageMain::BuildMenus() {
  auto edit = application_->AddMenu("Edit");
  if (!edit) {
    return false;
  }
  const auto add = [](toolkit::Menu &menu, const char *title,
                      const char *shortcut, std::function<void()> run) {
    auto item = menu.AddItem(title, shortcut);
    if (!item) {
      return static_cast<toolkit::MenuItem *>(nullptr);
    }
    item->get().OnPicked(std::move(run));
    return &item->get();
  };
  undo_ = add(edit->get(), "Undo", "Super+Z", [this] {
    if (DocumentWindow *window = Focused()) {
      window->Undo();
    }
  });
  redo_ = add(edit->get(), "Redo", "Super+Shift+Z", [this] {
    if (DocumentWindow *window = Focused()) {
      window->Redo();
    }
  });
  Ignore(edit->get().AddSeparator());
  clear_ = add(edit->get(), "Clear Canvas", "", [this] {
    if (DocumentWindow *window = Focused()) {
      window->ClearCanvas();
    }
  });
  auto view = application_->AddMenu("View");
  if (!view || undo_ == nullptr || redo_ == nullptr || clear_ == nullptr) {
    return false;
  }
  for (const ZoomItem &zoom : kZooms) {
    toolkit::MenuItem *item =
        add(view->get(), zoom.title, zoom.shortcut, [this, zoom = zoom.zoom] {
          if (DocumentWindow *window = Focused()) {
            window->SetZoom(zoom);
            UpdateMenus();
          }
        });
    if (item == nullptr) {
      return false;
    }
    zooms_.push_back(item);
  }
  UpdateMenus();
  return true;
}

DocumentWindow *ImageMain::Focused() {
  if (!focused_) {
    return nullptr;
  }
  const auto found = windows_.find(*focused_);
  return found == windows_.end() ? nullptr : found->second.get();
}

void ImageMain::UpdateMenus() {
  const DocumentWindow *window = Focused();
  if (undo_ != nullptr) {
    Ignore(undo_->SetEnabled(window != nullptr && window->CanUndo()));
  }
  if (redo_ != nullptr) {
    Ignore(redo_->SetEnabled(window != nullptr && window->CanRedo()));
  }
  if (clear_ != nullptr) {
    Ignore(clear_->SetEnabled(window != nullptr));
  }
  for (toolkit::MenuItem *item : zooms_) {
    Ignore(item->SetEnabled(window != nullptr));
  }
}

// Reads and decodes `path`; the canvas waits for the document window the
// session may ask for.
documents::OpenResult ImageMain::Read(const std::string &path) {
  auto bytes = files_->Read(path);
  if (!bytes) {
    return bytes.error();
  }
  auto canvas = DecodePng(bytes->Bytes(), pixels_);
  if (!canvas) {
    if (canvas.error() == CodecFailure::kNoMemory) {
      return documents::ReadFailure{documents::ReadFailure::Kind::kNoMemory, 0};
    }
    return documents::Unreadable{static_cast<int>(canvas.error())};
  }
  read_.emplace(std::move(*canvas));
  return documents::Opened{bytes->file};
}

documents::Shown ImageMain::Show(documents::DocId doc, const std::string &title,
                                 bool untitled,
                                 documents::DocumentEvents events) {
  std::optional<Canvas> canvas;
  if (!untitled && read_) {
    canvas = std::move(read_);
    read_.reset();
  } else if (new_) {
    canvas = std::move(new_);
    new_.reset();
  } else {
    auto made = Canvas::Make(kDefaultWidth, kDefaultHeight,
                             Rgba{255, 255, 255, 255}, pixels_);
    if (!made) {
      return documents::Shown::kNoMemory;
    }
    canvas.emplace(std::move(*made));
  }
  DocumentWindow::Handlers handlers;
  handlers.on_close_asked = std::move(events.close_asked);
  handlers.on_focused = [this, doc, focused = std::move(events.focused)] {
    focused_ = doc;
    UpdateMenus();
    if (focused) {
      focused();
    }
  };
  handlers.on_edited = std::move(events.edited);
  handlers.on_notice = std::move(events.notice);
  handlers.on_closed = [this, doc] {
    if (focused_ == doc) {
      focused_.reset();
    }
    windows_.erase(doc);
    UpdateMenus();
  };
  handlers.on_changed = [this] { UpdateMenus(); };
  auto window = std::make_unique<DocumentWindow>(
      *application_, ImageDocument::Of(std::move(*canvas), pixels_),
      std::move(handlers));
  if (!window->Open(title)) {
    return documents::Shown::kRefused;
  }
  windows_[doc] = std::move(window);
  return documents::Shown::kOpened;
}

void ImageMain::Raise(documents::DocId doc) {
  if (const auto found = windows_.find(doc); found != windows_.end()) {
    found->second->Raise();
  }
}

void ImageMain::Retitle(documents::DocId doc, const std::string &title) {
  if (const auto found = windows_.find(doc); found != windows_.end()) {
    found->second->SetTitle(title);
  }
}

void ImageMain::Close(documents::DocId doc) {
  if (const auto found = windows_.find(doc); found != windows_.end()) {
    found->second->Close();
  }
}

// The document's pixels as they stand, as a PNG file made now.
std::expected<documents::ByteChunks, documents::WriteFailure> ImageMain::Write(
    documents::DocId doc) {
  const auto found = windows_.find(doc);
  if (found == windows_.end()) {
    return std::unexpected(documents::WriteFailure::kGone);
  }
  auto file = EncodePng(found->second->Document().GetCanvas());
  if (!file) {
    return std::unexpected(documents::WriteFailure::kNoMemory);
  }
  auto bytes = std::make_shared<std::vector<std::uint8_t>>(std::move(*file));
  return documents::ByteChunks([bytes](const documents::ChunkSink &sink) {
    sink(std::string_view(reinterpret_cast<const char *>(bytes->data()),
                          bytes->size()));
  });
}

void ImageMain::Saved(documents::DocId doc) {
  if (const auto found = windows_.find(doc); found != windows_.end()) {
    found->second->Saved();
  }
}

std::optional<bool> ImageMain::EndDrag(documents::DocId doc) {
  if (const auto found = windows_.find(doc); found != windows_.end()) {
    return found->second->EndDrag();
  }
  return std::nullopt;
}

bool ImageMain::New() {
  ShowNewImageWindow();
  return false;
}

void ImageMain::ShowNewImageWindow() {
  if (new_window_) {
    new_window_->Raise();
    return;
  }
  NewImageWindow::Handlers handlers;
  handlers.on_create = [this](int width, int height) {
    auto made = Canvas::Make(width, height, Rgba{255, 255, 255, 255}, pixels_);
    if (!made) {
      session_.Notice("There isn't enough memory for a " +
                      std::to_string(width) + " \xC3\x97 " +
                      std::to_string(height) + " image.");
      return;
    }
    new_.emplace(std::move(*made));
    session_.AddUntitled();
  };
  handlers.on_closed = [this] { new_window_.reset(); };
  auto window = std::make_unique<NewImageWindow>(*application_,
                                                 std::move(handlers));
  if (window->Open()) {
    new_window_ = std::move(window);
  }
}

void ImageMain::Quitting() {
  if (new_window_) {
    new_window_->Close();
  }
  toolkit::ColorPicker::Of(*application_).Close();
}

void ImageMain::Settled() {
  read_.reset();
  new_.reset();
}

std::string ImageMain::UnreadableText(int reason) {
  switch (static_cast<CodecFailure>(reason)) {
    case CodecFailure::kNotPng:
      return "it isn't a PNG image";
    case CodecFailure::kTooLarge:
      return "it is larger than 4,096 \xC3\x97 4,096 pixels";
    case CodecFailure::kDamaged:
    case CodecFailure::kNoMemory:
      break;
  }
  return "it is damaged";
}

}  // namespace solibre::imageeditor
