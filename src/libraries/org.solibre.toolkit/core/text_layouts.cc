#include "text_layouts.h"

#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <utility>

#include "drawing/theme.h"
#include "kit/unique_fd.h"
#include "scene/text_layout.h"

namespace solibre::toolkit::detail {

void TextLayouts::OnTheme(std::string text, std::uint8_t fonts) {
  // The layouter reads the fonts, so it goes first.
  layouter_.reset();
  fonts_.reset();
  problem_.clear();
  theme_text_ = std::move(text);
  wanted_ = fonts;
  pending_.clear();
  waiting_ = true;
}

void TextLayouts::OnFont(kit::UniqueFd font) {
  if (!waiting_) {
    return;
  }
  pending_.push_back(std::move(font));
  if (pending_.size() >= wanted_) {
    waiting_ = false;
    Make();
  }
}

const display::Theme &TextLayouts::Theme() const { return fonts_->Theme(); }

void TextLayouts::Make() {
  auto made = maker_->Make(theme_text_, std::move(pending_), scale_);
  pending_.clear();
  if (!made) {
    problem_ = std::move(made.error());
    return;
  }
  fonts_ = *std::move(made);
  layouter_ = std::make_unique<display::TextLayouter>(
      fonts_->Shaper(), fonts_->Unicode(), scale_);
  ++generation_;
}

}  // namespace solibre::toolkit::detail
