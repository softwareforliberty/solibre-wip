#include "window_scene.h"

#include <cstdint>
#include <map>
#include <optional>
#include <utility>
#include <variant>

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
#include "rows.h"
#include "scene_draw.h"
#include "scene_tree.h"

namespace solibre::display {

WindowScene::WindowScene(WindowId id, const Tree &tree)
    : id_(id),
      tree_(&tree),
      size_{static_cast<double>(tree.Width()),
            static_cast<double>(tree.Height())},
      interaction_(id) {
  TrackRows();
}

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

std::vector<protocol::app::RowsWanted> WindowScene::TakeRowsWanted() {
  return std::exchange(wanted_, {});
}

void WindowScene::TrackRows() {
  std::map<NodeId, RowsTracker> kept;
  for (const NodeId id : tree_->Ids()) {
    const Node &node = *tree_->Find(id);
    if (const auto *list = std::get_if<ListProps>(&node.props)) {
      // A list that was there before keeps what it was asked.
      const auto before = rows_.find(id);
      RowsTracker tracker =
          before == rows_.end() ? RowsTracker{} : std::move(before->second);
      tracker.OnCommit(list->rows, HeldRows(*tree_, id));
      kept.emplace(id, std::move(tracker));
    }
  }
  rows_ = std::move(kept);
}

void WindowScene::FindWantedRows() {
  for (auto &[id, tracker] : rows_) {
    const std::optional<RectF> box = layout_.Box(id);
    if (!box) {
      continue;
    }
    const auto &list = std::get<ListProps>(tree_->Find(id)->props);
    const auto range =
        tracker.Due(WantedRows(list, 0, box->height), HeldRows(*tree_, id));
    if (range) {
      wanted_.push_back({id_, id, range->first, range->last});
    }
  }
}

void WindowScene::OnCreate(std::int64_t now, const Styling &styling) {
  motion_.OnCreate(*tree_, now, {styling.theme, variant_});
}

void WindowScene::OnCommit(const Tree &tree, const ChangedWindow &changed,
                           std::int64_t now, const Styling &styling) {
  tree_ = &tree;
  stale_ = true;
  TrackRows();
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
  FindWantedRows();
  Region damage = Diff(shown_, next_);
  std::swap(shown_, next_);
  stale_ = false;
  return damage;
}

void WindowScene::Draw(DrawList &list, const Region &region) const {
  DrawFrame(list, shown_, region);
}

}  // namespace solibre::display
