#include "window_scene.h"

#include <cstdint>
#include <utility>

#include <vector>
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "frame.h"

#include "interaction.h"
#include "layout.h"
#include "motion.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene_draw.h"
#include "scene_tree.h"

namespace solibre::display {

WindowScene::WindowScene(WindowId id, const Tree &tree)
    : tree_(&tree),
      size_{static_cast<double>(tree.Width()),
            static_cast<double>(tree.Height())},
      interaction_(id) {}

void WindowScene::OnPointer(const protocol::worker::Pointer &event) {
  const Effects effects = interaction_.OnPointer(event, shown_);
  for (const protocol::app::Region &region : effects.events) {
    events_.push_back(region);
  }
  stale_ = stale_ || effects.redraw;
}

std::vector<protocol::app::Region> WindowScene::TakeEvents() {
  return std::exchange(events_, {});
}

void WindowScene::OnCreate(std::int64_t now, const Styling &styling) {
  motion_.OnCreate(*tree_, now, {styling.theme, variant_});
}

void WindowScene::OnCommit(const Tree &tree, const ChangedWindow &changed,
                           std::int64_t now, const Styling &styling) {
  tree_ = &tree;
  stale_ = true;
  motion_.OnCommit(tree, changed, now, {styling.theme, variant_}, layout_);
}

void WindowScene::Resize(SizeD size) {
  size_ = size;
  stale_ = true;
}

void WindowScene::SetVariant(Variant variant) {
  if (variant != variant_) {
    variant_ = variant;
    motion_.Snap();
    stale_ = true;
  }
}

void WindowScene::Restyle() { stale_ = true; }

bool WindowScene::Animating(std::int64_t now) const {
  return animating_ || motion_.Running(now);
}

bool WindowScene::WantsFrame(std::int64_t now) const {
  return stale_ || Animating(now);
}

std::vector<EndedMotion> WindowScene::TakeEnded() {
  return std::exchange(ended_, {});
}

Region WindowScene::Frame(std::int64_t now, const Styling &styling) {
  layout_ = LayOut(*tree_, size_, *styling.theme, *styling.text);
  ResolveFrame(FrameInputs{tree_, &layout_, styling.theme, variant_,
                           styling.text, &motion_, now},
               next_);
  // What ended is shown at its committed value from the next frame on.
  for (const EndedMotion &ended : motion_.Ended(now)) {
    ended_.push_back(ended);
  }
  animating_ = motion_.Running(now);
  Region damage = Diff(shown_, next_);
  std::swap(shown_, next_);
  stale_ = false;
  return damage;
}

void WindowScene::Draw(DrawList &list, const Region &region) const {
  DrawFrame(list, shown_, region);
}

}  // namespace solibre::display
