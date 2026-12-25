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
#include <solibre/toolkit/status_bar.h>
#include <solibre/toolkit/text_area.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

#include "core/document_text.h"

// The sizes are the spec's Document window, in logical units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::texteditor {

namespace {

constexpr toolkit::Size kWindowSize{640, 480};
constexpr toolkit::Size kWindowMinimum{320, 200};

// What the status bar says before the ending: the encoding, and U+00B7 (the
// middle dot) as the separator.
constexpr std::string_view kEncodingPrefix = "UTF-8 \xC2\xB7 ";

}  // namespace

TextDocument::TextDocument(toolkit::Application &application,
                           memory::MemoryPort &memory)
    : Document(application, memory), application_(&application) {}

std::expected<void, appframework::Refusal> TextDocument::Read(
    appframework::FileBytes bytes) {
  if (!appframework::IsText(bytes.Bytes())) {
    return std::unexpected(appframework::Refusal::kUnreadable);
  }
  const Decoded decoded = Decode(bytes.Bytes());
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
  // The ending is fixed from the read for the document's life (R14).
  // A full-width bar shows no text of its own until the bar holds a label
  // (toolkit-polish R34 to R36 give the bar its widgets): the refusal is
  // ignored for now, so the window still opens.
  toolkit::Ignore(bar->get().SetText(std::string(kEncodingPrefix) +
                                     std::string(EndingName(ending_))));
  toolkit::TextArea &area = added->get();
  toolkit::Ignore(area.SetGrow(1));
  area.OnRefused([this](toolkit::AreaRefusal reason) {
    if (reason == toolkit::AreaRefusal::kNoMemory) {
      Refused();
    }
  });
  const std::string_view text =
      staged_ ? std::string_view(staged_->data.get(), staged_size_)
              : std::string_view();
  const auto set = area.SetText(text);
  staged_.reset();
  if (!set) {
    return std::unexpected(set.error());
  }
  area_ = area;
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
