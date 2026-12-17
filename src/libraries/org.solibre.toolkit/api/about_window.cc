#include "about_window.h"

// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include <solibre/toolkit/app_icon.h>
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/card_layout.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/link.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>

#include "core/about_lines.h"
// jscpd:ignore-end

namespace solibre::toolkit::detail {

namespace {

// The gap between a link line's text and its link, in units.
constexpr int kLinkGap = 4;

// A label of `text` in the body font, wrapped and centered.
std::expected<std::unique_ptr<Label>, Error> BodyLabel(
    const std::string &text) {
  auto label = Label::Body(text, "text.secondary");
  if (!label) {
    return label;
  }
  if (const auto wrapped = (*label)->SetWrap(Wrap::kWords); !wrapped) {
    return std::unexpected(wrapped.error());
  }
  if (const auto aligned = (*label)->SetAlign(TextAlign::kCentre); !aligned) {
    return std::unexpected(aligned.error());
  }
  return label;
}

// A line's text and its URL as a link, side by side, or the link under the
// text when the line is stacked, centered.
std::expected<std::unique_ptr<Container>, Error> LinkRow(
    const AboutLine &line, const std::string &url) {
  std::unique_ptr<Container> row = std::make_unique<Row>();
  if (line.stacked) {
    row = std::make_unique<Column>();
    if (const auto set = row->SetAlign(Align::kCentre); !set) {
      return std::unexpected(set.error());
    }
  } else if (const auto set = row->SetJustify(Justify::kCentre); !set) {
    return std::unexpected(set.error());
  }
  if (const auto set = row->SetGap(Metric::Units(kLinkGap)); !set) {
    return std::unexpected(set.error());
  }
  auto label = BodyLabel(line.text);
  if (!label) {
    return std::unexpected(label.error());
  }
  if (const auto added = row->Add(*std::move(label)); !added) {
    return std::unexpected(added.error());
  }
  if (const auto added = row->Add(std::make_unique<Link>(url, url)); !added) {
    return std::unexpected(added.error());
  }
  return row;
}

// Adds `widget`, or gives the error it was refused with.
template <typename W>
std::expected<void, Error> AddTo(
    Column &column, std::expected<std::unique_ptr<W>, Error> made) {
  if (!made) {
    return std::unexpected(made.error());
  }
  if (const auto added = column.Add(*std::move(made)); !added) {
    return std::unexpected(added.error());
  }
  return {};
}

// The name, then each line.
std::expected<void, Error> AddLines(Column &column, const AboutLines &lines) {
  if (!lines.name.empty()) {
    if (const auto added = AddTo(
            column, Label::Styled(lines.name, "font.title", "text.title"));
        !added) {
      return added;
    }
  }
  for (const AboutLine &line : lines.lines) {
    const auto added = line.url ? AddTo(column, LinkRow(line, *line.url))
                                : AddTo(column, BodyLabel(line.text));
    if (!added) {
      return added;
    }
  }
  return {};
}

}  // namespace

std::expected<void, Error> FillAboutWindow(Application &application,
                                           Window &window,
                                           const AboutLines &lines) {
  auto card = SetCardContent(window);
  if (!card) {
    return std::unexpected(card.error());
  }
  Column &column = card->get();
  if (const auto set = column.SetJustify(Justify::kCentre); !set) {
    return set;
  }
  if (const auto set = column.SetAlign(Align::kCentre); !set) {
    return set;
  }
  if (const auto added = column.Add(std::make_unique<AppIcon>(
          application, application.BundleFolder().value_or(""), lines.icon));
      !added) {
    return std::unexpected(added.error());
  }
  return AddLines(column, lines);
}

}  // namespace solibre::toolkit::detail
