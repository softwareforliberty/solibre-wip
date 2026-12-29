#include "menu_scroll.h"

#include <algorithm>
#include <cstdint>
#include <optional>

#include "scene/menus.h"

namespace solibre::display {

double MenuScroll::Height() const { return std::min(content_, room_); }

// The pointer's rest on an arrow row steps the items every 50 ms.
constexpr std::int64_t kStep = 50'000;

// The last offset shows the last item whole, under the `▲` row only.
double MenuScroll::Last() const {
  return content_ <= room_ ? 0.0 : content_ - room_ + scene::kMenuItemHeight;
}

void MenuScroll::Wheel(double dy) {
  offset_ = std::clamp(offset_ + dy, 0.0, Last());
}

void MenuScroll::Rest(Arrow on, std::int64_t now) {
  if ((on == Arrow::kAbove && !ArrowAbove()) ||
      (on == Arrow::kBelow && !ArrowBelow())) {
    on = Arrow::kNone;
  }
  if (on == resting_) {
    return;
  }
  resting_ = on;
  next_ = on == Arrow::kNone ? std::nullopt
                             : std::optional<std::int64_t>(now + kStep);
}

bool MenuScroll::Step(std::int64_t now) {
  if (!next_ || now < *next_) {
    return false;
  }
  const double item = scene::kMenuItemHeight;
  Wheel(resting_ == Arrow::kAbove ? -item : item);
  next_ = now + kStep;
  const bool shown = resting_ == Arrow::kAbove ? ArrowAbove() : ArrowBelow();
  if (!shown) {
    resting_ = Arrow::kNone;
    next_.reset();
  }
  return true;
}

std::optional<std::int64_t> MenuScroll::NextDeadline() const { return next_; }

bool MenuScroll::ArrowAbove() const { return offset_ > 0; }

// With the `▲` row shown, the items have its height less room; the `▼` row
// shows until the last item does, once that row has gone.
bool MenuScroll::ArrowBelow() const {
  const double above = ArrowAbove() ? scene::kMenuItemHeight : 0;
  return offset_ + room_ - above < content_;
}

}  // namespace solibre::display
