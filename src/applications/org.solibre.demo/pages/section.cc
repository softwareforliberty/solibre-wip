#include "pages/section.h"

#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <utility>

// jscpd:ignore-start (the pages share the toolkit headers they all use)
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/scroll_view.h>
#include <solibre/toolkit/separator.h>
#include <solibre/toolkit/types.h>
// jscpd:ignore-end

#include "core/pages.h"
#include "demo_result.h"

// The numbers are the spec's: R29's page and R33's lines, in logical units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::demo {
namespace {

using toolkit::AddTo;
using toolkit::Align;
using toolkit::AlignSelf;
using toolkit::All;
using toolkit::Column;
using toolkit::FirstError;
using toolkit::Label;
using toolkit::Metric;
using toolkit::Row;
using toolkit::Wrap;

constexpr int kPagePadding = 24;
constexpr int kPageGap = 16;
constexpr int kSectionGap = 8;
constexpr int kLineGap = 8;

}  // namespace

Result<PageBuilder> PageBuilder::Make(const PageSpec &spec) {
  PageBuilder builder;
  builder.spec_ = &spec;
  auto view = std::make_unique<toolkit::ScrollView>();
  const auto column = view->SetContent(std::make_unique<Column>());
  auto heading = Label::Styled(spec.title, "font.title", "text.title");
  if (!column) {
    return std::unexpected(column.error());
  }
  if (!heading) {
    return std::unexpected(heading.error());
  }
  Column &page = column->get();
  if (const auto styled =
          All({page.SetPadding(Metric::Units(kPagePadding)),
               page.SetGap(Metric::Units(kPageGap)),
               page.SetAlign(Align::kStretch), page.SetFill("card.fill")});
      !styled) {
    return std::unexpected(styled.error());
  }
  if (const auto added = page.Add(std::move(*heading)); !added) {
    return std::unexpected(added.error());
  }
  builder.column_ = &page;
  builder.page_.view = std::move(view);
  return builder;
}

Result<BuiltPage> BuildSections(
    const PageSpec &spec,
    const std::function<Result<void>(PageBuilder &)> &fill) {
  auto page = PageBuilder::Make(spec);
  if (!page) {
    return std::unexpected(page.error());
  }
  if (const auto built = fill(*page); !built) {
    return std::unexpected(built.error());
  }
  return page->Finish();
}

Result<std::reference_wrapper<Column>> PageBuilder::Section() {
  if (added_ >= spec_->sections.size()) {
    return std::unexpected(toolkit::Error::kOutOfRange);
  }
  if (added_ > 0) {
    if (const auto rule = column_->Add(std::make_unique<toolkit::Separator>());
        !rule) {
      return std::unexpected(rule.error());
    }
  }
  auto heading = Label::Styled(spec_->sections.at(added_).title, "font.heading",
                               "text.title");
  if (!heading) {
    return std::unexpected(heading.error());
  }
  const auto shown = column_->Add(std::move(*heading));
  const auto body = column_->Add(std::make_unique<Column>());
  if (const auto failed = FirstError(shown, body)) {
    return std::unexpected(*failed);
  }
  if (const auto set = All({body->get().SetGap(Metric::Units(kSectionGap)),
                            body->get().SetAlign(Align::kStretch)});
      !set) {
    return std::unexpected(set.error());
  }
  ++added_;
  page_.targets.push_back(&shown->get());
  return *body;
}

Result<std::reference_wrapper<Row>> AddLine(Column &section) {
  const auto row = AddTo(section, std::make_unique<Row>());
  if (!row) {
    return std::unexpected(row.error());
  }
  if (const auto set = All({row->get().SetGap(Metric::Units(kLineGap)),
                            row->get().SetAlign(Align::kCentre)});
      !set) {
    return std::unexpected(set.error());
  }
  return *row;
}

Result<NamedLine> AddNamedLine(Column &section, const std::string &name) {
  const auto line = AddLine(section);
  if (!line) {
    return std::unexpected(line.error());
  }
  const auto label = AddTo(line->get(), std::make_unique<Label>(name));
  if (!label) {
    return std::unexpected(label.error());
  }
  if (const auto set = label->get().SetShrink(0); !set) {
    return std::unexpected(set.error());
  }
  return NamedLine{.row = *line, .label = *label};
}

Result<std::reference_wrapper<Label>> AddParagraph(Column &section,
                                                   const std::string &text) {
  const auto label = AddTo(section, std::make_unique<Label>(text));
  if (!label) {
    return std::unexpected(label.error());
  }
  if (const auto wrapped = label->get().SetWrap(Wrap::kWords); !wrapped) {
    return std::unexpected(wrapped.error());
  }
  return *label;
}

Result<std::reference_wrapper<Label>> AddCaption(Column &section,
                                                 const std::string &text) {
  const auto label = AddParagraph(section, text);
  if (!label) {
    return label;
  }
  if (const auto colored = label->get().SetColour("text.secondary"); !colored) {
    return std::unexpected(colored.error());
  }
  return *label;
}

Result<std::reference_wrapper<toolkit::Button>> AddButton(
    Column &section, const std::string &title, std::function<void()> handler) {
  const auto button = AddTo(section, std::make_unique<toolkit::Button>(title));
  if (!button) {
    return std::unexpected(button.error());
  }
  button->get().OnClicked(std::move(handler));
  if (const auto aligned = button->get().SetAlignSelf(AlignSelf::kStart);
      !aligned) {
    return std::unexpected(aligned.error());
  }
  return *button;
}

}  // namespace solibre::demo
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
