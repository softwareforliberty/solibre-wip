#include "sidebar_parts.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/image.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/sidebar_list.h>
#include <solibre/toolkit/stock_icon.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>

#include "core/display_text.h"
#include "core/sidebar_rows.h"

// The numbers are the stock look of R1 and R17.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::toolkit::detail {

namespace {

constexpr int kRowHeight = 28;
constexpr int kIconSide = 16;
constexpr int kRowGap = 8;
constexpr int kIconButtonHeight = 32;

constexpr std::size_t kMostTitle = 255;

}  // namespace

bool RowTitleOk(const std::string &title) {
  return !title.empty() && title.size() <= kMostTitle && IsDisplayText(title);
}

bool RowIconOk(const std::optional<RowIcon> &icon) {
  if (!icon) {
    return true;
  }
  const auto *bundle = std::get_if<BundleIcon>(&icon->Source());
  return bundle == nullptr || !bundle->name.empty();
}

std::unique_ptr<Image> MakeRowIcon(Application &application,
                                   const RowIcon &icon) {
  auto image = std::make_unique<Image>(application);
  const auto *stock = std::get_if<StockIcon>(&icon.Source());
  // An icon that cannot be read leaves the image empty but in place, so the
  // title keeps the place Files' rows gave it.
  Ignore(stock != nullptr
             ? image->SetStockIcon(*stock, kIconSide)
             : image->SetIcon(application.BundleFolder().value_or(""),
                              std::get<BundleIcon>(icon.Source()).name,
                              kIconSide));
  Ignore(image->SetShrink(0));
  return image;
}

std::unique_ptr<Button> MakeRowButton(int padding) {
  auto button = std::make_unique<Button>("");
  Ignore(button->SetFill(kRowFill));
  Ignore(button->SetRadius(Metric::Units(6)));
  Ignore(button->SetHeight(Length::Units(kRowHeight)));
  Ignore(button->SetPadding(Metric::Units(0), Metric::Units(padding),
                            Metric::Units(0), Metric::Units(padding)));
  return button;
}

std::unique_ptr<Button> MakeIconButton(Application &application,
                                       const RowIcon &icon, int width) {
  auto button = MakeRowButton(0);
  Ignore(button->SetWidth(Length::Units(width)));
  Ignore(button->SetHeight(Length::Units(kIconButtonHeight)));
  Ignore(button->SetShrink(0));
  auto content = std::make_unique<Row>();
  Ignore(content->SetGrow(1));
  Ignore(content->SetAlign(Align::kCentre));
  Ignore(content->SetJustify(Justify::kCentre));
  Ignore(content->Add(MakeRowIcon(application, icon)));
  Ignore(button->SetContent(std::move(content)));
  return button;
}

std::unique_ptr<Row> MakeRowContent(Application &application,
                                    const std::string &title,
                                    const std::optional<RowIcon> &icon) {
  auto content = std::make_unique<Row>();
  Ignore(content->SetGrow(1));
  Ignore(content->SetGap(Metric::Units(kRowGap)));
  Ignore(content->SetAlign(Align::kCentre));
  if (icon) {
    Ignore(content->Add(MakeRowIcon(application, *icon)));
  }
  if (auto text = Label::Body(title, "text.body")) {
    Ignore((*text)->SetMaxLines(1));
    Ignore((*text)->SetOverflow(Overflow::kEllipsis));
    Ignore(content->Add(std::move(*text)));
  }
  return content;
}

std::optional<SidebarKey> SidebarKeyOf(const Key &key) {
  using Pair = std::pair<std::uint32_t, SidebarKey>;
  static constexpr std::array<Pair, 6> kKeys = {{
      {0xff52, SidebarKey::kUp},
      {0xff54, SidebarKey::kDown},
      {0xff50, SidebarKey::kHome},
      {0xff57, SidebarKey::kEnd},
      {0xff51, SidebarKey::kLeft},
      {0xff53, SidebarKey::kRight},
  }};
  const auto *found = std::ranges::find(kKeys, key.keysym, &Pair::first);
  if (!key.pressed || found == std::end(kKeys)) {
    return std::nullopt;
  }
  return found->second;
}

}  // namespace solibre::toolkit::detail
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
