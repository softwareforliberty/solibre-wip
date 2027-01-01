#include "pages/layout_page.h"

#include <expected>
#include <functional>
#include <initializer_list>
#include <memory>
#include <string>

// jscpd:ignore-start (the pages share the toolkit headers they all use)
#include <solibre/toolkit/box.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/card_layout.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/separator.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

#include "core/pages.h"
#include "demo_result.h"
#include "pages/collapsible_section.h"
#include "pages/group_box_section.h"
#include "pages/page_host.h"
#include "pages/section.h"

// The numbers are the Layout page's own, as the spec gives them.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::demo {
namespace {

using toolkit::AddTo;
using toolkit::Align;
using toolkit::All;
using toolkit::Box;
using toolkit::Button;
using toolkit::Column;
using toolkit::Container;
using toolkit::FirstError;
using toolkit::Label;
using toolkit::Length;
using toolkit::Metric;
using toolkit::Row;

constexpr int kSwatchPadding = 8;
constexpr int kSwatchRadius = 4;
constexpr int kCornerRadius = 12;
constexpr int kSeparatorHeight = 24;
constexpr int kAlignHeight = 56;
constexpr toolkit::Size kCardSize{.width = 320, .height = 160};

// Adds to `parent` a swatch: a box with a fill, a border, a radius and padding,
// holding `text`.
Result<std::reference_wrapper<Box>> AddSwatch(Container &parent,
                                              const std::string &text) {
  const auto box = AddTo(parent, std::make_unique<Box>());
  if (!box) {
    return std::unexpected(box.error());
  }
  const auto label = AddTo(box->get(), std::make_unique<Label>(text));
  if (!label) {
    return std::unexpected(label.error());
  }
  if (const auto set =
          All({box->get().SetFill("field.fill"),
               box->get().SetBorder("field.border", 1),
               box->get().SetRadius(Metric::Units(kSwatchRadius)),
               box->get().SetPadding(Metric::Units(kSwatchPadding))});
      !set) {
    return std::unexpected(set.error());
  }
  return *box;
}

// Adds a swatch for each of `texts` to `parent`.
Result<void> AddSwatches(Container &parent,
                         std::initializer_list<const char *> texts) {
  for (const char *text : texts) {
    if (const auto swatch = AddSwatch(parent, text); !swatch) {
      return std::unexpected(swatch.error());
    }
  }
  return {};
}

// The Row section: three swatches in a line.
Result<void> AddRow(Column &section) {
  const auto line = AddLine(section);
  if (!line) {
    return std::unexpected(line.error());
  }
  return AddSwatches(line->get(), {"One", "Two", "Three"});
}

// The Column section: two swatches 4 apart.
Result<void> AddColumn(Column &section) {
  const auto column = AddTo(section, std::make_unique<Column>());
  if (!column) {
    return std::unexpected(column.error());
  }
  if (const auto gap = column->get().SetGap(Metric::Units(4)); !gap) {
    return std::unexpected(gap.error());
  }
  return AddSwatches(column->get(), {"Above", "Below"});
}

// The Box section: a swatch with all four of its parts. A box places its child
// at its own width, so the text is short enough for the least window.
Result<void> AddBox(Column &section) {
  return AddSwatches(section, {"Fill, border, radius, padding"});
}

// One swatch of the Corners and edges section: the Box section's, with radius
// 12 and the corners and edges chosen (R54).
Result<void> AddCornerSwatch(Container &line, const std::string &text,
                             const toolkit::Corners &corners,
                             const toolkit::Edges &edges) {
  const auto swatch = AddSwatch(line, text);
  if (!swatch) {
    return std::unexpected(swatch.error());
  }
  return All({swatch->get().SetRadius(Metric::Units(kCornerRadius)),
              swatch->get().SetCorners(corners),
              swatch->get().SetBorderEdges(edges)});
}

// The Corners and edges section: swatches whose corners and border edges are
// each chosen alone.
Result<void> AddCorners(Column &section) {
  const auto line = AddLine(section);
  if (!line) {
    return std::unexpected(line.error());
  }
  const toolkit::Edges all_edges;
  const toolkit::Corners top_corners{.top_left = true,
                                     .top_right = true,
                                     .bottom_right = false,
                                     .bottom_left = false};
  const toolkit::Corners top_right{.top_left = false,
                                   .top_right = true,
                                   .bottom_right = false,
                                   .bottom_left = false};
  const toolkit::Edges top_and_right{
      .top = true, .right = true, .bottom = false, .left = false};
  return All(
      {AddCornerSwatch(line->get(), "Top corners", top_corners, all_edges),
       AddCornerSwatch(line->get(), "One corner", top_right, all_edges),
       AddCornerSwatch(line->get(), "Top and right", top_right,
                       top_and_right)});
}

// The Separator section: a vertical rule between two labels.
Result<void> AddSeparator(Column &section) {
  const auto line = AddLine(section);
  if (!line) {
    return std::unexpected(line.error());
  }
  const auto left = AddTo(line->get(), std::make_unique<Label>("Left"));
  const auto rule = AddTo(line->get(), std::make_unique<toolkit::Separator>(
                                           toolkit::Orientation::kVertical));
  const auto right = AddTo(line->get(), std::make_unique<Label>("Right"));
  if (const auto failed = FirstError(left, rule, right)) {
    return std::unexpected(*failed);
  }
  return All({left->get().SetShrink(0), right->get().SetShrink(0),
              line->get().SetHeight(Length::Units(kSeparatorHeight))});
}

// Opens the card layout's window: normal, its text and an OK button that closes
// it.
void ShowCard(toolkit::Application &application) {
  const auto made = application.CreateWindow("Card layout", kCardSize);
  if (!made) {
    return;
  }
  toolkit::Window &card = made->get();
  const auto content = toolkit::SetCardContent(card);
  if (!content) {
    return;
  }
  const auto text =
      AddTo(content->get(), std::make_unique<Label>("Laid out by CardLayout."));
  const auto buttons = toolkit::AddButtonRow(content->get());
  if (!text || !buttons) {
    return;
  }
  const auto ok = AddTo(buttons->get(), std::make_unique<Button>("OK"));
  if (ok) {
    ok->get().OnClicked([&card] { card.Close(); });
  }
}

// The Card layout section: a button that opens a window laid out by the card
// layout.
Result<void> AddCard(const PageHost &host, Column &section) {
  toolkit::Application *const application = &host.App();
  const auto show = AddButton(section, "Show Card Layout",
                              [application] { ShowCard(*application); });
  if (!show) {
    return std::unexpected(show.error());
  }
  return {};
}

// The Gap section: rows 0, 8 and 16 apart.
Result<void> AddGaps(Column &section) {
  for (const int gap : {0, 8, 16}) {
    const auto row = AddTo(section, std::make_unique<Row>());
    if (!row) {
      return std::unexpected(row.error());
    }
    if (const auto set = row->get().SetGap(Metric::Units(gap)); !set) {
      return std::unexpected(set.error());
    }
    const auto swatches = AddSwatches(row->get(), {"A", "B"});
    const auto last = AddSwatch(row->get(), std::to_string(gap));
    if (const auto failed = FirstError(swatches, last)) {
      return std::unexpected(*failed);
    }
  }
  return {};
}

// The Align section: rows of a short and a tall swatch, aligned each way.
Result<void> AddAligns(Column &section) {
  for (const Align align :
       {Align::kStart, Align::kCentre, Align::kEnd, Align::kStretch}) {
    const auto row = AddLine(section);
    if (!row) {
      return std::unexpected(row.error());
    }
    if (const auto set = All({row->get().SetAlign(align),
                              row->get().SetHeight(Length::Units(kAlignHeight)),
                              row->get().SetGap(Metric::Units(0))});
        !set) {
      return std::unexpected(set.error());
    }
    const auto swatches = AddSwatches(row->get(), {"A", "Tall\nitem"});
    if (!swatches) {
      return swatches;
    }
  }
  return {};
}

// The Grow and shrink section: a swatch that grows, and one that is fixed.
Result<void> AddGrow(Column &section) {
  const auto line = AddLine(section);
  if (!line) {
    return std::unexpected(line.error());
  }
  const auto grows = AddSwatch(line->get(), "Grows");
  const auto fixed = AddSwatch(line->get(), "Fixed");
  if (const auto failed = FirstError(grows, fixed)) {
    return std::unexpected(*failed);
  }
  return All({grows->get().SetGrow(1), fixed->get().SetShrink(0)});
}

}  // namespace

Result<BuiltPage> BuildLayoutPage(const PageSpec &spec, PageHost &host) {
  return BuildSections(spec, [&host](PageBuilder &page) {
    return All(
        {InSection(page, AddRow), InSection(page, AddColumn),
         InSection(page, AddBox), InSection(page, AddCorners),
         InSection(page, AddSeparator),
         InSection(page,
                   [&host](Column &section) { return AddCard(host, section); }),
         InSection(page, AddGaps), InSection(page, AddAligns),
         InSection(page, AddGrow), InSection(page, AddGroupBoxes),
         InSection(page, [&host](Column &section) {
           return AddCollapsibleSections(host.App(), section);
         })});
  });
}

}  // namespace solibre::demo
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
