#include "text_document.h"

// jscpd:ignore-start (a source names the headers it uses, as its header does)
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/app-framework/document.h>
#include <solibre/app-framework/document_files.h>
#include <solibre/memory/memory.h>
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/area_text.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/status_bar.h>
#include <solibre/toolkit/text_area.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

#include "core/document_text.h"
#include "core/status_texts.h"
#include "view_menu.h"

// The sizes are the spec's Document window, in logical units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::texteditor {

namespace {

constexpr toolkit::Size kWindowSize{.width = 640, .height = 480};
constexpr toolkit::Size kWindowMinimum{.width = 320, .height = 200};

// What the status bar says before the ending: the encoding, and U+00B7 (the
// middle dot) as the separator.
constexpr std::string_view kEncodingPrefix = "UTF-8 \xC2\xB7 ";

}  // namespace

TextDocument::TextDocument(toolkit::Application &application,
                           memory::MemoryPort &memory, ViewMenu &view)
    : Document(application, memory), application_(&application), view_(&view) {}

std::expected<void, appframework::Refusal> TextDocument::Read(
    appframework::FileBytes bytes) {
  if (!appframework::IsText(bytes.Bytes())) {
    return std::unexpected(appframework::Refusal::kUnreadable);
  }
  const Decoded decoded = Decode(bytes.Bytes());
  if (area_) {
    // A shown document (file-tracking R33): the window's text is replaced, its
    // steps stay on the stack, and the bar names the ending read. A set the
    // toolkit refuses leaves the text and the ending as they were.
    const auto set =
        area_->get().SetText(std::string_view(bytes.data.get(), decoded.size));
    if (!set) {
      return std::unexpected(appframework::Refusal::kNoMemory);
    }
    ending_ = decoded.ending;
    if (encoding_) {
      toolkit::Ignore(encoding_->get().SetText(
          std::string(kEncodingPrefix) + std::string(EndingName(ending_))));
    }
    return {};
  }
  staged_size_ = decoded.size;
  ending_ = decoded.ending;
  staged_ = std::move(bytes);
  return {};
}

std::expected<std::reference_wrapper<toolkit::Window>, toolkit::Error>
TextDocument::Show(const std::string &title) {
  return appframework::ShowDocumentWindow(
      *application_, title, kWindowSize, kWindowMinimum,
      [this](toolkit::Window &window) { return Fill(window); });
}

std::expected<void, toolkit::Error> TextDocument::Fill(
    toolkit::Window &window) {
  const auto content = window.SetContent(std::make_unique<toolkit::Column>());
  if (!content) {
    return std::unexpected(content.error());
  }
  toolkit::Column &column = content->get();
  toolkit::Ignore(column.SetAlign(toolkit::Align::kStretch));
  const auto added =
      column.Add(std::make_unique<toolkit::TextArea>(*application_));
  const auto bar =
      column.Add(std::make_unique<toolkit::StatusBar>(*application_));
  if (!added) {
    return std::unexpected(added.error());
  }
  if (!bar) {
    return std::unexpected(bar.error());
  }
  toolkit::TextArea &area = added->get();
  // The caret shows the focus (R56).
  toolkit::Ignore(area.SetFocusRing(false));
  if (const auto filled = FillBar(bar->get(), area); !filled) {
    return std::unexpected(filled.error());
  }
  toolkit::Ignore(area.SetGrow(1));
  area.OnRefused([this](toolkit::AreaRefusal reason) {
    if (reason == toolkit::AreaRefusal::kNoMemory) {
      Refused();
    }
  });
  area.OnHeld([this] { Accepted(); });
  const std::string_view text =
      staged_ ? std::string_view(staged_->data.get(), staged_size_)
              : std::string_view();
  const auto set = area.SetText(text);
  staged_.reset();
  if (!set) {
    return std::unexpected(set.error());
  }
  area_ = area;
  // Only a bar whose window is made for good follows the menu.
  follower_.emplace(view_->Follow(bar->get()));
  return {};
}

// The bar's five labels (toolkit-polish R36): the caret's place, the line
// count, the selection, room, and the encoding with the file's ending, which
// is fixed from the read for the document's life (adoption R14).
std::expected<void, toolkit::Error> TextDocument::FillBar(
    toolkit::StatusBar &bar, toolkit::TextArea &area) {
  const auto place = bar.Add(std::make_unique<toolkit::Label>(""));
  const auto count = bar.Add(std::make_unique<toolkit::Label>(""));
  const auto selection = bar.Add(std::make_unique<toolkit::Label>(""));
  const auto room = bar.Add(std::make_unique<toolkit::Label>(""));
  const auto encoding = bar.Add(std::make_unique<toolkit::Label>(
      std::string(kEncodingPrefix) + std::string(EndingName(ending_))));
  for (const auto *added : {&place, &count, &selection, &room, &encoding}) {
    if (!*added) {
      return std::unexpected(added->error());
    }
  }
  toolkit::Ignore(room->get().SetGrow(1));
  encoding_ = encoding->get();
  toolkit::Label &place_label = place->get();
  toolkit::Label &count_label = count->get();
  toolkit::Label &selection_label = selection->get();
  // The labels are the bar's, which the window holds as long as the area.
  const auto show = [&place_label, &count_label,
                     &selection_label](const toolkit::TextAreaCaret &caret) {
    toolkit::Ignore(
        place_label.SetText(PositionText(caret.line, caret.column)));
    toolkit::Ignore(count_label.SetText(LineCountText(caret.lines)));
    toolkit::Ignore(selection_label.SetText(SelectionText(caret.selected)));
  };
  show(area.Caret());
  area.OnCaretChanged(show);
  return {};
}

appframework::Chunks TextDocument::Write() {
  toolkit::AreaText text = area_ ? area_->get().Text() : toolkit::AreaText();
  const Encoder encoder(ending_);
  return
      [text = std::move(text), encoder](const appframework::ChunkSink &sink) {
        text.ForEachChunk(
            [&](std::string_view chunk) { sink(encoder.Encode(chunk)); });
      };
}

void TextDocument::Settle(std::function<void(bool done)> done) {
  application_->Post([done = std::move(done)] { done(true); });
}

}  // namespace solibre::texteditor
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
