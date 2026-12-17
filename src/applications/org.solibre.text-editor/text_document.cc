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
  const auto decoded = Decode(bytes.Bytes());
  if (!decoded) {
    return std::unexpected(toolkit::Refusal::kNotText);
  }
  staged_size_ = decoded->size;
  ending_ = decoded->ending;
  staged_ = std::move(bytes);
  return {};
}

// jscpd:ignore-start (a document makes its window as a spreadsheet does)
std::expected<std::reference_wrapper<toolkit::Window>, toolkit::Error>
TextDocument::Show(const std::string &title) {
  auto made = application_->CreateWindow(title, kWindowSize,
                                         {.minimum = kWindowMinimum});
  if (!made) {
    return std::unexpected(made.error());
  }
  toolkit::Window &window = made->get();
  const auto content =
      window.SetContent(std::make_unique<toolkit::TextArea>(*application_));
  if (!content) {
    window.Close();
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
    window.Close();
    return std::unexpected(set.error());
  }
  area_ = area;
  return std::ref(window);
}

// jscpd:ignore-end

toolkit::TextChunks TextDocument::Write() {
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
