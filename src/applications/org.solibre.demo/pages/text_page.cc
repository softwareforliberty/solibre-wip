#include "pages/text_page.h"

#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

// jscpd:ignore-start (the pages share the toolkit headers they all use)
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/link.h>
#include <solibre/toolkit/search_field.h>
#include <solibre/toolkit/text_area.h>
#include <solibre/toolkit/text_field.h>
#include <solibre/toolkit/types.h>
// jscpd:ignore-end

#include "core/demo_state.h"
#include "core/pages.h"
#include "demo_result.h"
#include "pages/page_host.h"
#include "pages/section.h"

// The numbers and texts are the Text page's own, as the spec gives them.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::demo {
namespace {

using toolkit::AddTo;
using toolkit::AlignSelf;
using toolkit::All;
using toolkit::Column;
using toolkit::FirstError;
using toolkit::Label;
using toolkit::Length;
using toolkit::Overflow;
using toolkit::TextField;
using toolkit::Wrap;

constexpr int kDigitsWidth = 160;
constexpr int kAreaHeight = 120;
constexpr const char *kRingCaption =
    "Focus each area: the first draws a focus ring, the second only its caret.";

// The paragraph, whose Hebrew and Arabic words read right to left.
constexpr const char *kParagraph =
    "This window is laid out, drawn and animated by its scene worker, so it "
    "keeps working when the app is busy. Resize it to see this text reflow.";
constexpr const char *kBidirectional =
    "Hebrew \xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D and Arabic "
    "\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7 read right to left.";
constexpr const char *kCut =
    "A single line that is cut with an ellipsis where it does not fit the "
    "width of the window.";

// The Label section: the title font, a paragraph, a line cut with an
// ellipsis, and the line of two scripts that read right to left.
Result<void> AddLabels(Column &section) {
  auto title = Label::Styled("Title font", "font.title", "text.title");
  if (!title) {
    return std::unexpected(title.error());
  }
  const auto titled = AddTo(section, std::move(*title));
  const auto paragraph = AddParagraph(section, kParagraph);
  const auto cut = AddParagraph(section, kCut);
  const auto both = AddParagraph(section, kBidirectional);
  if (const auto failed = FirstError(titled, paragraph, cut, both)) {
    return std::unexpected(*failed);
  }
  return All({cut->get().SetWrap(Wrap::kNone), cut->get().SetMaxLines(1),
              cut->get().SetOverflow(Overflow::kEllipsis)});
}

// The Link section: a link that tracks whether it was visited.
Result<void> AddLink(Column &section) {
  const auto link = AddTo(
      section, std::make_unique<toolkit::Link>(
                   "solibre.example", std::string("https://solibre.example/")));
  if (!link) {
    return std::unexpected(link.error());
  }
  link->get().SetTracksVisited(true);
  return All(
      {link->get().SetShrink(0), link->get().SetAlignSelf(AlignSelf::kStart)});
}

// The Text field section: a field and a caption of what was typed in it.
Result<void> AddTextField(Column &section) {
  const auto field = AddTo(section, std::make_unique<TextField>());
  const auto caption = AddCaption(section, DemoState::Echo(""));
  if (const auto failed = FirstError(field, caption)) {
    return std::unexpected(*failed);
  }
  Label *const echo = &caption->get();
  field->get().OnEdited(
      [echo](const std::string &text) -> std::optional<std::string> {
        [[maybe_unused]] const auto set = echo->SetText(DemoState::Echo(text));
        return std::nullopt;
      });
  return field->get().SetPlaceholder("Type something");
}

// The Digits field section: a field 160 wide that keeps only digits.
Result<void> AddDigitsField(Column &section) {
  const auto field = AddTo(section, std::make_unique<TextField>());
  if (!field) {
    return std::unexpected(field.error());
  }
  field->get().OnEdited(
      [](const std::string &text) -> std::optional<std::string> {
        return DemoState::Digits(text);
      });
  field->get().SetFirstFocus(false);
  return All({field->get().SetPlaceholder("Digits only"),
              field->get().SetWidth(Length::Units(kDigitsWidth)),
              field->get().SetAlignSelf(AlignSelf::kStart)});
}

// The Search field section: a field and a caption of what it searches.
Result<void> AddSearchField(Column &section) {
  const auto field = AddTo(section, std::make_unique<toolkit::SearchField>());
  const auto caption = AddCaption(section, DemoState::Caption("Searching", ""));
  if (const auto failed = FirstError(field, caption)) {
    return std::unexpected(*failed);
  }
  field->get().SetFirstFocus(false);
  Label *const searching = &caption->get();
  field->get().OnEdited(
      [searching](const std::string &text) -> std::optional<std::string> {
        [[maybe_unused]] const auto set =
            searching->SetText(DemoState::Caption("Searching", text));
        return std::nullopt;
      });
  return {};
}

// A text area 120 high in `line`, taking an equal share of the line's width
// and holding `text`; its focus ring is `ring` (R57).
Result<void> AddArea(const PageHost &host, toolkit::Container &line,
                     std::string_view text, bool ring) {
  const auto area =
      AddTo(line, std::make_unique<toolkit::TextArea>(host.App()));
  if (!area) {
    return std::unexpected(area.error());
  }
  if (const auto failed =
          FirstError(area->get().SetHeight(Length::Units(kAreaHeight)),
                     area->get().SetGrow(1), area->get().SetFocusRing(ring),
                     area->get().SetText(text))) {
    return std::unexpected(*failed);
  }
  return {};
}

// The Text area section: two areas side by side, the first with a focus ring
// and the second without, and a caption saying which draws what (R57).
Result<void> AddTextArea(const PageHost &host, Column &section) {
  const auto line = AddLine(section);
  if (!line) {
    return std::unexpected(line.error());
  }
  const auto caption = AddCaption(section, kRingCaption);
  return All(
      {AddArea(host, line->get(),
               "A text area holds many lines.\nIt scrolls and edits.", true),
       AddArea(host, line->get(),
               "This area draws no focus ring.\nIts caret shows focus.", false),
       caption ? Result<void>{} : std::unexpected(caption.error())});
}

}  // namespace

Result<BuiltPage> BuildTextPage(const PageSpec &spec, PageHost &host) {
  return BuildSections(spec, [&host](PageBuilder &page) {
    return All({InSection(page, AddLabels), InSection(page, AddLink),
                InSection(page, AddTextField), InSection(page, AddDigitsField),
                InSection(page, AddSearchField),
                InSection(page, [&host](Column &section) {
                  return AddTextArea(host, section);
                })});
  });
}

}  // namespace solibre::demo
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
