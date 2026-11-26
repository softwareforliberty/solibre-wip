#include "window_scene.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include <vector>
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "frame.h"

#include "field_editor.h"
#include "interaction.h"
#include "layout.h"
#include "motion.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "rows.h"
#include "scene_draw.h"
#include "scene_tree.h"
#include "text_layout.h"

namespace solibre::display {
namespace {

// Whether the committed tree has the node, and it takes input.
NodeState StateOf(const Tree &tree, NodeId id) {
  const Node *node = tree.Find(id);
  if (node == nullptr) {
    return NodeState::kGone;
  }
  bool enabled = true;
  if (const auto *button = std::get_if<ButtonProps>(&node->props)) {
    enabled = button->enabled;
  } else if (const auto *field = std::get_if<FieldProps>(&node->props)) {
    enabled = field->enabled;
  }
  return enabled ? NodeState::kEnabled : NodeState::kDisabled;
}

const ResolvedNode *ShownNode(const ResolvedFrame &frame, NodeId id) {
  for (const ResolvedNode &node : frame.nodes) {
    if (node.id == id) {
      return &node;
    }
  }
  return nullptr;
}

// The layout of a text of no bytes: one boundary, at its start.
const TextLayout &EmptyLayout() {
  static const TextLayout kEmpty = [] {
    TextLayout layout;
    layout.stops.push_back({});
    return layout;
  }();
  return kEmpty;
}

}  // namespace

WindowScene::WindowScene(WindowId id, const Tree &tree)
    : id_(id),
      tree_(&tree),
      size_{static_cast<double>(tree.Width()),
            static_cast<double>(tree.Height())},
      interaction_(id) {
  TrackRows();
}

std::vector<FieldChange> WindowScene::TakeChanges() {
  return std::exchange(changes_, {});
}

void WindowScene::EditField(const FieldEdit &edit, std::int64_t now) {
  const Node *node = tree_->Find(edit.node);
  const auto *props =
      node == nullptr ? nullptr : std::get_if<FieldProps>(&node->props);
  const ResolvedNode *shown = ShownNode(shown_, edit.node);
  if (props == nullptr || shown == nullptr) {
    return;
  }
  // A field with no text has the layout of none; one that shows its text
  // has it laid out, and one that does not cannot be edited.
  const TextLayout *layout =
      props->text.empty() ? &EmptyLayout() : shown->text.get();
  if (layout == nullptr) {
    return;
  }
  FieldEditor &editor =
      editors_.try_emplace(edit.node, props->text.size()).first->second;
  const FieldView view{props->text, layout, shown_.scale};
  std::optional<std::string> text;
  switch (edit.kind) {
    case FieldEdit::Kind::kKey:
      text = editor.Key(edit.key, edit.shift, view);
      break;
    case FieldEdit::Kind::kInsert:
      text = editor.Insert(edit.text, props->max_length, view);
      break;
    case FieldEdit::Kind::kPress:
      editor.PressAt(edit.x - shown->text_origin.x, edit.shift, now, view);
      break;
    case FieldEdit::Kind::kDrag:
      editor.DragTo(edit.x - shown->text_origin.x, view);
      break;
  }
  if (text) {
    changes_.push_back({edit.node, std::move(*text)});
  }
  stale_ = true;
}

void WindowScene::Apply(const Effects &effects, std::int64_t now) {
  for (const FieldEdit &edit : effects.edits) {
    EditField(edit, now);
  }
  for (const protocol::app::Region &region : effects.events) {
    events_.push_back(region);
  }
  for (const protocol::app::Submitted &submitted : effects.submitted) {
    submitted_.push_back(submitted);
  }
  stale_ = stale_ || effects.redraw;
}

void WindowScene::OnPointer(const protocol::worker::Pointer &event,
                            std::int64_t now) {
  Apply(interaction_.OnPointer(event, shown_), now);
}

bool WindowScene::OnKey(const protocol::worker::Key &key) {
  const Effects effects =
      interaction_.OnKey(KeyInput{key.keysym, key.text, key.pressed}, shown_);
  Apply(effects, 0);
  return effects.taken;
}

void WindowScene::OnFocus(bool focused) {
  Apply(interaction_.OnFocus(focused, shown_), 0);
}

std::vector<protocol::app::Submitted> WindowScene::TakeSubmitted() {
  return std::exchange(submitted_, {});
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
  interaction_.Retain([&tree](NodeId id) { return StateOf(tree, id); });
  std::erase_if(editors_, [&tree](const auto &entry) {
    const Node *node = tree.Find(entry.first);
    return node == nullptr || node->kind != protocol::app::NodeKind::kField;
  });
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

std::optional<FieldShown> WindowScene::ShownField(NodeId id,
                                                  const TextLayout &layout,
                                                  double inner, double scale) {
  const Node *node = tree_->Find(id);
  const auto *props =
      node == nullptr ? nullptr : std::get_if<FieldProps>(&node->props);
  if (props == nullptr) {
    return std::nullopt;
  }
  // The focused field has an editor to show its caret, at the end of its text.
  if (interaction_.Focused() == id) {
    editors_.try_emplace(id, props->text.size());
  }
  const auto found = editors_.find(id);
  if (found == editors_.end()) {
    return std::nullopt;
  }
  FieldEditor &editor = found->second;
  const FieldView view{props->text, &layout, scale};
  editor.Settle(view);
  FieldShown shown;
  shown.scroll = editor.Scroll(view, inner);
  shown.caret = editor.Caret();
  shown.selection = editor.Selection();
  return shown;
}

Region WindowScene::Frame(std::int64_t now, const Styling &styling) {
  layout_ = LayOut(*tree_, size_, *styling.theme, *styling.text);
  const StatesOf states = [this](NodeId node) {
    return interaction_.States(node);
  };
  const double scale = styling.text->Scale();
  const FieldsOf fields = [this, scale](NodeId id, const TextLayout &layout,
                                        double inner) {
    return ShownField(id, layout, inner, scale);
  };
  ResolveFrame(FrameInputs{tree_, &layout_, styling.theme, variant_,
                           styling.text, &motion_, now, &states, &fields},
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
  // A first focus that waited for the first frame is given now, and shown by
  // the next.
  Apply(interaction_.OnFrame(shown_), now);
  return damage;
}

void WindowScene::Draw(DrawList &list, const Region &region) const {
  DrawFrame(list, shown_, region);
}

}  // namespace solibre::display
