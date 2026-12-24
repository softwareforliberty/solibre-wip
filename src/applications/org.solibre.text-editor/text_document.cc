#include "text_document.h"

// jscpd:ignore-start (a source names the headers it uses, as its header does)
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/area_text.h>
#include <solibre/toolkit/document.h>
#include <solibre/toolkit/document_files.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/memory.h>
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

}  // namespace

TextDocument::TextDocument(toolkit::Application &application,
                           toolkit::MemoryPort &memory)
    : Document(application, memory), application_(&application) {}

std::expected<void, toolkit::Refusal> TextDocument::Read(
    toolkit::FileBytes bytes) {
  if (!toolkit::IsText(bytes.Bytes())) {
    return std::unexpected(toolkit::Refusal::kUnreadable);
  }
  const Decoded decoded = Decode(bytes.Bytes());
  staged_size_ = decoded.size;
  ending_ = decoded.ending;
  staged_ = std::move(bytes);
  return {};
}

std::expected<std::reference_wrapper<toolkit::Window>, toolkit::Error>
TextDocument::Show(const std::string &title) {
  return toolkit::ShowDocumentWindow(
      *application_, title, kWindowSize, kWindowMinimum,
      [this](toolkit::Window &window) { return Fill(window); });
}

std::expected<void, toolkit::Error> TextDocument::Fill(
    toolkit::Window &window) {
  const auto content =
      window.SetContent(std::make_unique<toolkit::TextArea>(*application_));
  if (!content) {
    return std::unexpected(content.error());
  }
  toolkit::TextArea &area = content->get();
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

toolkit::Chunks TextDocument::Write() {
  toolkit::AreaText text = area_ ? area_->get().Text() : toolkit::AreaText();
  const Encoder encoder(ending_);
  return [text = std::move(text), encoder](const toolkit::ChunkSink &sink) {
    text.ForEachChunk(
        [&](std::string_view chunk) { sink(encoder.Encode(chunk)); });
  };
}

void TextDocument::Settle(std::function<void(bool done)> done) {
  application_->Post([done = std::move(done)] { done(true); });
}

}  // namespace solibre::texteditor
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
