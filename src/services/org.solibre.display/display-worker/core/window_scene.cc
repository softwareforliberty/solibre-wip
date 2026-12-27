#include "window_scene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include <vector>

#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/glyphs.h"
#include "drawing/theme.h"
#include "frame.h"
#include "grid_editor.h"
#include "grid_view.h"
#include "number_fit.h"
#include "scene/grid_geometry.h"

#include "interaction.h"
#include "layout.h"
#include "motion.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "rows.h"
#include "scene/area_caret.h"
#include "scene/area_editor.h"
#include "scene/area_layout.h"
#include "scene/area_layout_lines.h"
#include "scene/area_lines.h"
#include "scene/field_editor.h"
#include "scene/text_keys.h"
#include "scene/text_layout.h"
#include "scene/theme_fonts.h"
#include "scene/undo_history.h"
#include "scene/values.h"
#include "scene_draw.h"
#include "scene_tree.h"
#include "scroller.h"
#include "tokens.h"
#include "tooltip.h"

namespace solibre::display {
namespace {

bool IsPageKey(TextCommand key) {
  return key == TextCommand::kPageUp || key == TextCommand::kPageDown;
}

// Whether the committed tree has the node, and it takes input. A hidden node
// takes none, so a focused control in it loses focus (R70).
NodeState StateOf(const Tree &tree, NodeId id) {
  const Node *node = tree.Find(id);
  if (node == nullptr) {
    return NodeState::kGone;
  }
  return IsEnabledIn(tree, id) && !IsHiddenIn(tree, id) ? NodeState::kEnabled
                                                        : NodeState::kDisabled;
}

// The earlier of two deadlines, either of which may be none.
std::optional<std::int64_t> Earlier(std::optional<std::int64_t> one,
                                    std::optional<std::int64_t> other) {
  if (!one || !other) {
    return one ? one : other;
  }
  return std::min(*one, *other);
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
TextLayout EmptyLayout() {
  TextLayout layout;
  layout.stops.push_back({});
  return layout;
}

}  // namespace

WindowScene::WindowScene(WindowId id, const Tree &tree)
    : id_(id),
      tree_(&tree),
      size_{static_cast<double>(tree.Width()),
            static_cast<double>(tree.Height())},
      interaction_(id),
      empty_layout_(EmptyLayout()) {
  TrackRows();
  TrackScrollers();
  NoteGrids(0);
}

std::vector<FieldChange> WindowScene::TakeChanges() {
  return std::exchange(changes_, {});
}

namespace {

// What one edit does to a field's editor, and the text it gives when it
// changes the text.
std::optional<std::string> Edited(FieldEditor &editor, const FieldEdit &edit,
                                  double origin_x, std::uint16_t max_length,
                                  std::int64_t now, const FieldView &view) {
  switch (edit.kind) {
    case FieldEdit::Kind::kKey:
      return editor.Key(edit.key, edit.shift, view, now);
    case FieldEdit::Kind::kInsert:
      return editor.Insert(edit.text, max_length, view, now);
    case FieldEdit::Kind::kPress:
      editor.PressAt(edit.x - origin_x, edit.shift, now, view);
      break;
    case FieldEdit::Kind::kDrag:
      editor.DragTo(edit.x - origin_x, view);
      break;
  }
  return std::nullopt;
}

// R51: a key that undoes or redoes, in a field or area that joins the app's
// stack, is the app's to order: it is sent as `undo-asked`, not done.
bool AsksTheApp(bool joins, bool is_key, TextCommand key) {
  return joins && is_key &&
         (key == TextCommand::kUndo || key == TextCommand::kRedo);
}

// What one call asked of a scroll bar's scroller; `y` is the pointer's in the
// node's units.
void CallBar(Scroller &scroller, const BarCall &call, double y,
             std::int64_t now) {
  using Kind = BarCall::Kind;
  switch (call.kind) {
    case Kind::kOver:
      scroller.SetBarOver(true, now);
      break;
    case Kind::kLeave:
      scroller.SetBarOver(false, now);
      break;
    case Kind::kDragBegin:
      scroller.BeginDrag(y, now);
      break;
    case Kind::kDragTo:
      scroller.DragTo(y, now);
      break;
    case Kind::kDragEnd:
      scroller.EndDrag(now);
      break;
    case Kind::kPageBegin:
      scroller.BeginPage(y, now);
      break;
    case Kind::kPageTo:
      scroller.PageTo(y);
      break;
    case Kind::kPageEnd:
      scroller.EndPage(now);
      break;
  }
}

}  // namespace

void WindowScene::EditField(const FieldEdit &edit, std::int64_t now,
                            const Styling &styling) {
  const Node *node = tree_->Find(edit.node);
  const auto *props =
      node == nullptr ? nullptr : std::get_if<FieldProps>(&node->props);
  const ResolvedNode *shown = ShownNode(shown_, edit.node);
  if (props == nullptr || shown == nullptr) {
    return;
  }
  // The field's current text is laid out now, not taken from the last frame,
  // which R46's pacing may have left at an older text (R34). A field with no
  // text has the layout of none.
  const std::shared_ptr<const TextLayout> laid =
      props->text.empty() ? nullptr
                          : LayFieldText(*styling.theme, *props,
                                         shown->box.width, *styling.text);
  const TextLayout *layout = laid == nullptr ? &empty_layout_ : laid.get();
  FieldEditor &editor = EditorOf(edit.node, *props);
  const FieldView view{props->text, layout, shown_.scale};
  if (AsksTheApp(editor.Joins(), edit.kind == FieldEdit::Kind::kKey,
                 edit.key)) {
    undo_asked_.push_back(edit.key == TextCommand::kRedo);
    stale_ = true;
    return;
  }
  std::optional<std::string> text =
      Edited(editor, edit, shown->text_origin.x, props->max_length, now, view);
  if (text) {
    editors_.at(edit.node).text = *text;
    changes_.push_back({edit.node, std::move(*text)});
  }
  stale_ = true;
}

void WindowScene::ApplyEdits(const Effects &effects, std::int64_t now,
                             const Styling &styling) {
  for (const FieldEdit &edit : effects.edits) {
    EditField(edit, now, styling);
  }
  for (const AreaEdit &edit : effects.area_edits) {
    EditArea(edit, now, styling);
  }
  for (const GridInput &input : effects.grid_inputs) {
    ApplyGridInput(input, now, styling);
  }
  Apply(effects, now);
}

void WindowScene::Apply(const Effects &effects, std::int64_t now) {
  for (const protocol::app::Region &region : effects.events) {
    events_.push_back(region);
  }
  for (const protocol::app::Submitted &submitted : effects.submitted) {
    submitted_.push_back(submitted);
  }
  flips_.insert(flips_.end(), effects.flips.begin(), effects.flips.end());
  dividers_.insert(dividers_.end(), effects.dividers.begin(),
                   effects.dividers.end());
  stale_ = stale_ || !effects.dividers.empty();
  field_focus_.insert(field_focus_.end(), effects.field_focus.begin(),
                      effects.field_focus.end());
  text_pointers_.insert(text_pointers_.end(), effects.text_pointers.begin(),
                        effects.text_pointers.end());
  for (const BarCall &call : effects.bars) {
    ApplyBar(call, now);
  }
  if (effects.reveal) {
    Reveal(*effects.reveal, now);
  }
  stale_ = stale_ || effects.redraw;
}

void WindowScene::OnPointer(const protocol::worker::Pointer &event,
                            std::int64_t now, const Styling &styling) {
  ApplyEdits(interaction_.OnPointer(event, shown_), now, styling);
  if (event.kind == protocol::worker::PointerKind::kPress) {
    StopGlides(now);
    DismissTooltip();
  }
  stale_ = UpdateTooltip(shown_, now) || stale_;
  NoteEvent(now, true);
}

bool WindowScene::OnKey(const protocol::worker::Key &key, std::int64_t now,
                        const Styling &styling) {
  const Effects effects =
      interaction_.OnKey(KeyInput{key.keysym, key.text, key.pressed}, shown_);
  ApplyEdits(effects, now, styling);
  if (key.pressed) {
    DismissTooltip();
  }
  NoteEvent(now, true);
  return effects.taken;
}

void WindowScene::OnScroll(const protocol::worker::Scroll &event,
                           std::int64_t now) {
  // Any scroll event stops the glide of the nodes under the pointer.
  StopGlides(now);
  const bool finger = event.source == protocol::worker::ScrollSource::kFinger;
  if (finger && event.stop) {
    LiftFinger(event, now);
    return;
  }
  // A grid scrolls across as well as down (R13).
  if (event.dy == 0 && (event.dx == 0 || grids_.empty())) {
    return;
  }
  const std::optional<NodeId> target = ScrollTarget(event, now);
  if (!target) {
    return;
  }
  if (finger) {
    gesture_ = target;
  }
  ScrollNode(*target, event, now);
  stale_ = true;
}

// The node the event scrolls: a finger's gesture stays with the scroll it began
// on, and any other event goes to the first under the pointer that can move.
std::optional<NodeId> WindowScene::ScrollTarget(
    const protocol::worker::Scroll &event, std::int64_t now) const {
  if (event.source == protocol::worker::ScrollSource::kFinger && gesture_) {
    return gesture_;
  }
  const std::vector<NodeId> held = HeldScrollTargets();
  const auto movable = std::ranges::find_if(
      held, [&](NodeId id) { return CanScroll(id, event, now); });
  return movable == held.end() ? std::nullopt : std::optional(*movable);
}

// Scrolls the grid, across and down, or the scroll, down.
void WindowScene::ScrollNode(NodeId id, const protocol::worker::Scroll &event,
                             std::int64_t now) {
  if (const auto grid = grids_.find(id); grid != grids_.end()) {
    grid->second.view.OnScroll(event.source, event.dx, event.dy, false, now);
  } else {
    scrollers_.at(id).OnScroll(event.source, event.dy, false, now);
  }
}

// Whether the scroll or grid can move for the event: a grid by either axis.
bool WindowScene::CanScroll(NodeId id, const protocol::worker::Scroll &event,
                            std::int64_t now) const {
  if (const auto grid = grids_.find(id); grid != grids_.end()) {
    return (event.dy != 0 && grid->second.view.Y().CanMove(event.dy, now)) ||
           (event.dx != 0 && grid->second.view.X().CanMove(event.dx, now));
  }
  return event.dy != 0 && scrollers_.find(id)->second.CanMove(event.dy, now);
}

// A finger's lift goes to the scroll it moved, wherever the pointer is.
void WindowScene::LiftFinger(const protocol::worker::Scroll &event,
                             std::int64_t now) {
  if (const auto grid = gesture_ ? grids_.find(*gesture_) : grids_.end();
      grid != grids_.end()) {
    grid->second.view.OnScroll(event.source, 0, 0, true, now);
    stale_ = true;
  } else if (const auto moved =
                 gesture_ ? scrollers_.find(*gesture_) : scrollers_.end();
             moved != scrollers_.end()) {
    moved->second.OnScroll(event.source, 0, true, now);
    stale_ = true;
  }
  gesture_.reset();
}

// R47: the pointer's node with a tooltip, in `frame`, is what the rest of the
// tooltip follows. The tooltip's clock is in milliseconds.
bool WindowScene::UpdateTooltip(const ResolvedFrame &frame, std::int64_t now) {
  constexpr std::int64_t kMicrosPerMs = 1000;
  const std::optional<PointF> at = interaction_.PointerPlace();
  const std::optional<NodeId> was = tooltip_.Shown();
  tooltip_.Over(at ? TooltipUnder(frame, at->x, at->y) : std::nullopt,
                now / kMicrosPerMs);
  return tooltip_.Shown() != was;
}

// What ended is shown at its committed value from the next frame on.
void WindowScene::NoteEnded(std::int64_t now) {
  for (const EndedMotion &ended : motion_.Ended(now)) {
    ended_.push_back(ended);
  }
  animating_ = motion_.Running(now) || ScrollersAnimating(now);
}

// The tooltip follows the frame about to show: a node hidden or gone under the
// pointer takes its tooltip with it (R47).
void WindowScene::ResolveShownTooltip(const Styling &styling,
                                      std::int64_t now) {
  UpdateTooltip(next_, now);
  if (const auto shown = tooltip_.Shown()) {
    next_.tooltip = ResolveTooltip(next_, *tree_, *shown, *styling.theme,
                                   variant_, *styling.text);
  }
}

// A press or a key hides the tooltip, and none shows for the node the pointer
// is on until it has been over another.
void WindowScene::DismissTooltip() {
  stale_ = stale_ || tooltip_.Shown().has_value();
  tooltip_.Dismiss();
}

void WindowScene::OnTime(std::int64_t now) {
  constexpr std::int64_t kMicrosPerMs = 1000;
  if (tooltip_.Tick(now / kMicrosPerMs)) {
    stale_ = true;
  }
  for (auto &entry : scrollers_) {
    entry.second.OnTime(now);
  }
  for (auto &entry : grids_) {
    entry.second.view.X().OnTime(now);
    entry.second.view.Y().OnTime(now);
  }
  AutoScrollAreas(now);
}

// R6: a press held above or below an area scrolls it a line every 50 ms.
void WindowScene::AutoScrollAreas(std::int64_t now) {
  for (auto &[id, state] : areas_) {
    const auto due = state.editor.NextDeadline();
    const auto scroller = scrollers_.find(id);
    const Node *node = tree_->Find(id);
    const ResolvedNode *shown = ShownNode(shown_, id);
    if (!due || *due > now || state.layout == nullptr ||
        scroller == scrollers_.end() || node == nullptr || shown == nullptr) {
      continue;
    }
    const auto &props = std::get<AreaProps>(node->props);
    const double scale = state.scale;
    const double height = state.view_height;
    AreaLayoutLines lines(*state.layout, props.text);
    const double offset = scroller->second.Offset(now) * scale;
    if (const auto delta =
            state.editor.AutoScroll(now, offset, height, lines)) {
      scroller->second.ScrollBy(*delta / scale, now);
    }
    stale_ = true;
  }
}

// Does what one event asked of the scroller of a node's scroll bar (R72,
// R74, R75): `y` is the pointer's, in device pixels from the window's top.
void WindowScene::ApplyBar(const BarCall &call, std::int64_t now) {
  const ResolvedNode *node = ShownNode(shown_, call.node);
  if (const auto grid = grids_.find(call.node);
      grid != grids_.end() && node != nullptr) {
    ApplyGridBar(call, grid->second, *node, now);
    return;
  }
  const auto found = scrollers_.find(call.node);
  if (found == scrollers_.end() || node == nullptr) {
    return;
  }
  CallBar(found->second, call, call.y / shown_.scale - node->box.y, now);
  stale_ = true;
}

// A grid's bars scroll from the cell area's own top and left, one scroller on
// each axis (R13).
void WindowScene::ApplyGridBar(const BarCall &call, GridState &state,
                               const ResolvedNode &node, std::int64_t now) {
  const scene::GridBox area = state.view.CellArea();
  const double across = call.x / shown_.scale - node.box.x - area.x;
  const double down = call.y / shown_.scale - node.box.y - area.y;
  const bool over =
      call.kind == BarCall::Kind::kOver || call.kind == BarCall::Kind::kLeave;
  if (over) {
    CallBar(state.view.X(), call, across, now);
    CallBar(state.view.Y(), call, down, now);
  } else if (call.horizontal) {
    CallBar(state.view.X(), call, across, now);
  } else {
    CallBar(state.view.Y(), call, down, now);
  }
  stale_ = true;
}

// The scrolls under the pointer in the shown frame that the committed tree
// still holds: the frame can be older than the tree (R46's pacing).
std::vector<NodeId> WindowScene::HeldScrollTargets() const {
  std::vector<NodeId> targets = interaction_.ScrollTargets(shown_);
  std::erase_if(targets, [this](NodeId id) {
    return !scrollers_.contains(id) && !grids_.contains(id);
  });
  return targets;
}

void WindowScene::StopGlides(std::int64_t now) {
  for (const NodeId id : HeldScrollTargets()) {
    if (const auto grid = grids_.find(id); grid != grids_.end()) {
      grid->second.view.X().StopGlide(now);
      grid->second.view.Y().StopGlide(now);
    } else {
      scrollers_.find(id)->second.StopGlide(now);
    }
  }
}

void WindowScene::Reveal(NodeId id, std::int64_t now) {
  std::optional<RectF> rect = layout_.Box(id);
  NodeId current = id;
  while (rect) {
    // The nearest scroll or list that holds the node.
    const Node *node = tree_->Find(current);
    if (node == nullptr) {
      return;
    }
    NodeId frame = node->parent;
    while (frame != 0 && !scrollers_.contains(frame)) {
      node = tree_->Find(frame);
      if (node == nullptr) {
        return;
      }
      frame = node->parent;
    }
    const auto found = scrollers_.find(frame);
    const std::optional<RectF> box = layout_.Box(frame);
    if (found == scrollers_.end() || !box) {
      return;
    }
    found->second.Reveal(rect->y, rect->y + rect->height, now);
    stale_ = true;
    // Where the rectangle is in the frame that holds this one.
    rect = RectF{box->x + rect->x, box->y + rect->y - found->second.Offset(now),
                 rect->width, rect->height};
    current = frame;
  }
}

std::optional<std::int64_t> WindowScene::NextDeadline(std::int64_t now) const {
  std::optional<std::int64_t> next = NextBlink(now);
  for (const auto &entry : scrollers_) {
    next = Earlier(next, entry.second.NextDeadline(now));
  }
  for (const auto &entry : grids_) {
    for (const Scroller *scroller :
         {&entry.second.view.X(), &entry.second.view.Y()}) {
      next = Earlier(next, scroller->NextDeadline(now));
    }
  }
  for (const auto &entry : areas_) {
    next = Earlier(next, entry.second.editor.NextDeadline());
  }
  if (const auto due = tooltip_.Deadline()) {
    constexpr std::int64_t kMicrosPerMs = 1000;
    next = Earlier(next, *due * kMicrosPerMs);
  }
  return next;
}

void WindowScene::OnFocus(bool focused, std::int64_t now) {
  Apply(interaction_.OnFocus(focused, shown_), now);
  NoteEvent(now, true);
}

FieldEditor &WindowScene::EditorOf(NodeId id, const FieldProps &props) {
  FieldEditor &editor = editors_.try_emplace(id, props).first->second.editor;
  editor.JoinUndo(props.joins_undo);
  return editor;
}

const FieldEditor *WindowScene::FocusedEditor() const {
  const std::optional<NodeId> focused = interaction_.Focused();
  if (!focused) {
    return nullptr;
  }
  const auto found = editors_.find(*focused);
  return found == editors_.end() ? nullptr : &found->second.editor;
}

std::optional<NodeId> WindowScene::FocusedTextNode() const {
  const std::optional<NodeId> focused = interaction_.Focused();
  const Node *node = focused ? tree_->Find(*focused) : nullptr;
  if (node == nullptr || (!std::holds_alternative<FieldProps>(node->props) &&
                          !std::holds_alternative<AreaProps>(node->props))) {
    return std::nullopt;
  }
  return focused;
}

void WindowScene::BlinkEditorOf(NodeId id, bool takes_focus, std::int64_t now) {
  const Node *node = tree_->Find(id);
  const auto restart = [takes_focus, now](auto &editor) {
    if (takes_focus) {
      editor.TakeFocus(now);
    } else {
      editor.Touch(now);
    }
  };
  if (const auto *props = std::get_if<FieldProps>(&node->props)) {
    restart(EditorOf(id, *props));
  } else {
    restart(AreaOf(id, std::get<AreaProps>(node->props)).editor);
  }
}

void WindowScene::NoteEvent(std::int64_t now, bool event) {
  const std::optional<NodeId> focused = FocusedTextNode();
  const bool keyboard = interaction_.KeyboardFocus();
  if (focused) {
    const bool takes =
        keyboard && (focused != blinking_ || !blinking_keyboard_);
    if (takes || event) {
      BlinkEditorOf(*focused, takes, now);
    }
  }
  if (blinking_ && blinking_ != focused) {
    // R51: a field's steps leave the stack with the focus; an area's stay.
    if (const auto left = editors_.find(*blinking_); left != editors_.end()) {
      left->second.editor.LoseFocus();
    }
  }
  blinking_ = focused;
  blinking_keyboard_ = keyboard;
}

std::optional<std::int64_t> WindowScene::NextBlink(std::int64_t now) const {
  if (const AreaState *area = FocusedArea()) {
    return area->editor.NextBlink(now, interaction_.KeyboardFocus());
  }
  const FieldEditor *editor = FocusedEditor();
  if (editor == nullptr) {
    return std::nullopt;
  }
  return editor->NextBlink(now, interaction_.KeyboardFocus());
}

bool WindowScene::CaretDue(std::int64_t now) const {
  if (const AreaState *area = FocusedArea()) {
    return area->editor.CaretShown(now, interaction_.KeyboardFocus()) !=
           caret_drawn_;
  }
  const FieldEditor *editor = FocusedEditor();
  return editor != nullptr &&
         editor->CaretShown(now, interaction_.KeyboardFocus()) != caret_drawn_;
}

std::optional<protocol::worker::CursorShape> WindowScene::TakeCursor() {
  using Shape = protocol::worker::CursorShape;
  const std::optional<NodeId> hovered = interaction_.Hovered();
  const ResolvedNode *node = hovered ? ShownNode(shown_, *hovered) : nullptr;
  const Shape shape = CursorOver(node);
  if (shape == cursor_) {
    return std::nullopt;
  }
  cursor_ = shape;
  return shape;
}

std::vector<protocol::app::BoxSized> WindowScene::TakeBoxSizes() {
  return std::exchange(box_sizes_, {});
}

// The boxes that ask for their size are those of the committed tree; a box
// that still asks keeps what it was last told.
void WindowScene::NoteSizeBoxes() {
  std::map<NodeId, std::optional<std::pair<int, int>>> asking;
  for (const NodeId id : tree_->Ids()) {
    const auto *box = std::get_if<BoxProps>(&tree_->Find(id)->props);
    if (box != nullptr && box->report_size) {
      const auto found = sized_.find(id);
      asking.emplace(id, found == sized_.end() ? std::nullopt : found->second);
    }
  }
  sized_ = std::move(asking);
}

// Lays the committed tree out, and queues the box sizes it made due.
void WindowScene::LayOutTree(const Styling &styling) {
  layout_ = LayOut(*tree_, size_, *styling.theme, *styling.text);
  ReportBoxSizes();
}

// Queues each asking box whose size, in units, is not the one last reported.
void WindowScene::ReportBoxSizes() {
  for (auto &[id, last] : sized_) {
    const std::optional<RectF> box = layout_.Box(id);
    if (!box) {
      continue;
    }
    const std::pair<int, int> size{static_cast<int>(std::lround(box->width)),
                                   static_cast<int>(std::lround(box->height))};
    if (last != size) {
      last = size;
      box_sizes_.push_back({id_, id, size.first, size.second});
    }
  }
}

std::vector<protocol::app::Hovered> WindowScene::TakeHovered() {
  std::optional<NodeId> now = interaction_.Hovered();
  if (now) {
    const Node *node = tree_->Find(*now);
    const auto *button =
        node != nullptr ? std::get_if<ButtonProps>(&node->props) : nullptr;
    if (button == nullptr || !button->hover_events) {
      now.reset();
    }
  }
  if (now == hover_told_) {
    return {};
  }
  std::vector<protocol::app::Hovered> told;
  if (hover_told_) {
    told.push_back({id_, *hover_told_, false});
  }
  if (now) {
    told.push_back({id_, *now, true});
  }
  hover_told_ = now;
  return told;
}

void WindowScene::ForgetCursor() {
  cursor_ = protocol::worker::CursorShape::kArrow;
}

std::vector<NodeId> WindowScene::TakeFlips() {
  return std::exchange(flips_, {});
}

std::vector<DividerMove> WindowScene::TakeDividers() {
  return std::exchange(dividers_, {});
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

void WindowScene::TrackScrollers() {
  std::map<NodeId, Scroller> kept;
  for (const NodeId id : tree_->Ids()) {
    const protocol::app::NodeKind kind = tree_->Find(id)->kind;
    if (kind == protocol::app::NodeKind::kScroll ||
        kind == protocol::app::NodeKind::kList ||
        kind == protocol::app::NodeKind::kTextArea) {
      const auto before = scrollers_.find(id);
      kept.emplace(id, before == scrollers_.end() ? Scroller{}
                                                  : std::move(before->second));
    }
  }
  scrollers_ = std::move(kept);
  if (gesture_ && !scrollers_.contains(*gesture_)) {
    gesture_.reset();
  }
}

void WindowScene::UpdateScrollers(std::int64_t now, const Styling &styling) {
  const Theme &theme = *styling.theme;
  const ScrollTiming timing{
      ResolveDuration(theme, scene::Quantity{"motion.scroll", 0}),
      ResolveDuration(theme, scene::Quantity{"motion.fade", 0})};
  for (auto &[id, scroller] : scrollers_) {
    scroller.SetTiming(timing);
    const std::optional<RectF> box = layout_.Box(id);
    if (!box) {
      continue;
    }
    const Node *node = tree_->Find(id);
    const auto *area =
        node == nullptr ? nullptr : std::get_if<AreaProps>(&node->props);
    if (area != nullptr) {
      if (styling.unicode != nullptr) {
        const AreaGeometry geometry =
            GeometryOf(*area, *box, theme, styling.text->Scale());
        AreaState &state = AreaOf(id, *area);
        LayoutOf(state, *area, geometry, styling);
        UpdateAreaExtent(id, state, *area, geometry, box->height, now);
      }
    } else if (const std::optional<double> content =
                   layout_.ContentHeight(id)) {
      scroller.SetExtent(box->height, *content, now);
    }
  }
  for (auto &[id, state] : grids_) {
    state.view.X().SetTiming(timing);
    state.view.Y().SetTiming(timing);
    if (const std::optional<RectF> box = layout_.Box(id)) {
      state.view.SetBox(box->width, box->height, now);
    }
  }
}

// ----- Text areas (R2 to R10, R45).

WindowScene::AreaState &WindowScene::AreaOf(NodeId id, const AreaProps &props) {
  const auto [found, made] = areas_.try_emplace(id);
  if (made) {
    found->second.sets = props.sets;
  }
  found->second.editor.JoinUndo(props.joins_undo);
  return found->second;
}

WindowScene::AreaGeometry WindowScene::GeometryOf(const AreaProps &props,
                                                  const RectF &box,
                                                  const Theme &theme,
                                                  double scale) {
  const auto [left, top, right, bottom] =
      ResolvePadding(theme, props.container.padding);
  AreaGeometry geometry;
  geometry.origin = {(box.x + left) * scale, (box.y + top) * scale};
  geometry.inner_width = std::max(0.0, box.width - left - right) * scale;
  geometry.inner_height = std::max(0.0, box.height - top - bottom) * scale;
  geometry.padding = top + bottom;
  geometry.scale = scale;
  return geometry;
}

AreaLayout &WindowScene::LayoutOf(AreaState &state, const AreaProps &props,
                                  const AreaGeometry &geometry,
                                  const Styling &styling) {
  const FontId font = ResolveFont(*styling.theme, props.font);
  state.view_height = geometry.inner_height;
  state.scale = geometry.scale;
  if (state.layout == nullptr || state.font != font) {
    state.layout = std::make_unique<AreaLayout>(*styling.text, *styling.unicode,
                                                font, geometry.inner_width);
    state.font = font;
    state.width = geometry.inner_width;
  } else if (state.width != geometry.inner_width) {
    state.layout->SetWidth(geometry.inner_width);
    state.width = geometry.inner_width;
  }
  return *state.layout;
}

void WindowScene::UpdateAreaExtent(NodeId id, AreaState &state,
                                   const AreaProps &props,
                                   const AreaGeometry &geometry,
                                   double box_height, std::int64_t now) {
  state.content = state.layout->ContentHeight(props.text) / geometry.scale +
                  geometry.padding;
  if (const auto scroller = scrollers_.find(id); scroller != scrollers_.end()) {
    scroller->second.SetExtent(box_height, state.content, now);
  }
}

void WindowScene::RevealCaret(NodeId id, AreaState &state,
                              const AreaProps &props,
                              const AreaGeometry &geometry, std::int64_t now) {
  const auto scroller = scrollers_.find(id);
  if (state.layout == nullptr || scroller == scrollers_.end()) {
    return;
  }
  AreaLayoutLines lines(*state.layout, props.text);
  const double offset = scroller->second.Offset(now) * geometry.scale;
  if (const auto target =
          state.editor.Reveal(offset, geometry.inner_height, lines)) {
    scroller->second.ScrollBy((*target - offset) / geometry.scale, now);
  }
  stale_ = true;
}

std::optional<WindowScene::AreaContext> WindowScene::ContextOf(
    NodeId id, const Styling &styling) {
  const Node *node = tree_->Find(id);
  const auto *props =
      node == nullptr ? nullptr : std::get_if<AreaProps>(&node->props);
  const ResolvedNode *shown = ShownNode(shown_, id);
  const auto scroller = scrollers_.find(id);
  if (props == nullptr || shown == nullptr || styling.unicode == nullptr ||
      scroller == scrollers_.end()) {
    return std::nullopt;
  }
  AreaContext context;
  context.props = props;
  context.box_height = shown->box.height;
  context.scroller = &scroller->second;
  context.geometry =
      GeometryOf(*props, shown->box, *styling.theme, shown_.scale);
  context.state = &AreaOf(id, *props);
  context.layout = &LayoutOf(*context.state, *props, context.geometry, styling);
  return context;
}

std::optional<AreaChange> WindowScene::RunAreaEdit(const AreaEdit &edit,
                                                   const AreaContext &context,
                                                   std::int64_t now) {
  AreaState &state = *context.state;
  const AreaGeometry &geometry = context.geometry;
  const AreaProps &props = *context.props;
  AreaLayoutLines lines(*context.layout, props.text);
  const double offset = context.scroller->Offset(now) * geometry.scale;
  const PointF at{edit.x - geometry.origin.x,
                  edit.y - geometry.origin.y + offset};
  switch (edit.kind) {
    case AreaEdit::Kind::kKey: {
      // A page is the area's height less one visual line, and the area
      // scrolls as far as the caret moves.
      const LinePlace was = lines.PlaceOf(state.editor.Caret());
      auto change = state.editor.Key(
          edit.key, edit.shift, now, props.text, lines,
          std::max(was.height, geometry.inner_height - was.height));
      if (!change && IsPageKey(edit.key)) {
        const LinePlace now_at = lines.PlaceOf(state.editor.Caret());
        context.scroller->ScrollBy((now_at.top - was.top) / geometry.scale,
                                   now);
      }
      return change;
    }
    case AreaEdit::Kind::kInsert:
      return state.editor.Insert(edit.text, now, props.text);
    case AreaEdit::Kind::kPress:
      state.editor.PressAt(at, edit.shift, static_cast<std::int64_t>(edit.time),
                           geometry.scale, lines);
      break;
    case AreaEdit::Kind::kDrag:
      state.editor.DragTo(at, offset, geometry.inner_height, now, lines);
      break;
    case AreaEdit::Kind::kRelease:
      state.editor.Release();
      break;
  }
  return std::nullopt;
}

void WindowScene::EditArea(const AreaEdit &edit, std::int64_t now,
                           const Styling &styling) {
  const auto context = ContextOf(edit.node, styling);
  if (!context) {
    return;
  }
  if (AsksTheApp(context->state->editor.Joins(),
                 edit.kind == AreaEdit::Kind::kKey, edit.key)) {
    undo_asked_.push_back(edit.key == TextCommand::kRedo);
    stale_ = true;
    return;
  }
  if (auto change = RunAreaEdit(edit, *context, now)) {
    area_changes_.push_back({edit.node, *std::move(change)});
  } else {
    RevealCaret(edit.node, *context->state, *context->props, context->geometry,
                now);
  }
  stale_ = true;
}

namespace {

// The reports of the editors of fields, or of areas, by node.
template <typename Editors>
std::vector<std::pair<NodeId, TextStepEvent>> StepsOf(Editors &editors) {
  std::vector<std::pair<NodeId, TextStepEvent>> steps;
  for (auto &entry : editors) {
    for (const TextStepEvent &event : entry.second.editor.TakeEvents()) {
      steps.emplace_back(entry.first, event);
    }
  }
  return steps;
}

}  // namespace

void WindowScene::UndoText(NodeId node, std::uint32_t serial, bool redo,
                           std::int64_t now, const Styling &styling) {
  const Node *found = tree_->Find(node);
  if (found == nullptr) {
    return;
  }
  if (const auto *field = std::get_if<FieldProps>(&found->props)) {
    FieldEditor &editor = EditorOf(node, *field);
    const FieldView view{field->text, &empty_layout_, shown_.scale};
    if (auto text = editor.UndoSerial(serial, redo, view)) {
      editors_.at(node).text = *text;
      changes_.push_back({node, *std::move(text)});
      stale_ = true;
    }
    return;
  }
  const auto *area = std::get_if<AreaProps>(&found->props);
  const auto context =
      area == nullptr ? std::nullopt : ContextOf(node, styling);
  if (!context) {
    return;
  }
  if (auto change =
          context->state->editor.UndoSerial(serial, redo, area->text)) {
    area_changes_.push_back({node, *std::move(change)});
  }
  stale_ = true;
  NoteEvent(now, false);
}

void WindowScene::TextBreak(NodeId node, std::uint32_t serial) {
  if (const auto field = editors_.find(node); field != editors_.end()) {
    field->second.editor.TextBreak(serial);
  }
  if (const auto area = areas_.find(node); area != areas_.end()) {
    area->second.editor.TextBreak(serial);
  }
}

void WindowScene::EndTypingRuns() {
  for (auto &entry : editors_) {
    if (entry.second.editor.Joins()) {
      entry.second.editor.TextBreak();
    }
  }
  for (auto &entry : areas_) {
    if (entry.second.editor.Joins()) {
      entry.second.editor.TextBreak();
    }
  }
}

std::vector<std::pair<NodeId, TextStepEvent>> WindowScene::TakeFieldSteps() {
  return StepsOf(editors_);
}

std::vector<std::pair<NodeId, TextStepEvent>> WindowScene::TakeAreaSteps() {
  return StepsOf(areas_);
}

std::vector<bool> WindowScene::TakeUndoAsked() {
  return std::exchange(undo_asked_, {});
}

WindowScene::AreaCarets WindowScene::TakeAreaCarets() {
  AreaCarets taken;
  std::erase_if(reported_carets_, [this, &taken](const auto &entry) {
    const bool gone = !areas_.contains(entry.first);
    if (gone) {
      taken.gone.push_back(entry.first);
    }
    return gone;
  });
  for (const auto &[id, state] : areas_) {
    const Node *node = tree_->Find(id);
    const auto *props =
        node == nullptr ? nullptr : std::get_if<AreaProps>(&node->props);
    if (props == nullptr) {
      continue;
    }
    const std::array<std::uint64_t, 4> key{state.editor.Caret(),
                                           state.editor.Anchor(), props->serial,
                                           props->sets};
    // An area not reported yet is reported, whatever its key.
    const auto [sent, first] = reported_carets_.try_emplace(id, key);
    if (!first && sent->second == key) {
      continue;
    }
    sent->second = key;
    taken.reports.emplace_back(
        id, CaretOf(props->text, state.editor.Caret(), state.editor.Anchor()));
  }
  return taken;
}

std::vector<AreaChangeOf> WindowScene::TakeAreaChanges() {
  return std::exchange(area_changes_, {});
}

void WindowScene::AreaEdited(NodeId node, const AreaChange &change,
                             std::int64_t now, const Styling &styling) {
  const auto context = ContextOf(node, styling);
  if (!context) {
    return;
  }
  const AreaGeometry &geometry = context->geometry;
  const double offset = context->scroller->Offset(now) * geometry.scale;
  const double shift =
      context->layout->Edited(context->props->text, change.start, change.end,
                              change.inserted.Size(), offset);
  if (shift != 0) {
    context->scroller->Shift(shift / geometry.scale, now);
  }
  UpdateAreaExtent(node, *context->state, *context->props, geometry,
                   context->box_height, now);
  RevealCaret(node, *context->state, *context->props, geometry, now);
}

const WindowScene::AreaState *WindowScene::FocusedArea() const {
  const std::optional<NodeId> focused = interaction_.Focused();
  const auto found = focused ? areas_.find(*focused) : areas_.end();
  return found == areas_.end() ? nullptr : &found->second;
}

std::optional<AreaView> WindowScene::ShownArea(NodeId id, double width,
                                               double height, std::int64_t now,
                                               const Styling &styling) {
  const Node *node = tree_->Find(id);
  const auto *props =
      node == nullptr ? nullptr : std::get_if<AreaProps>(&node->props);
  const auto scroller = scrollers_.find(id);
  if (props == nullptr || styling.unicode == nullptr ||
      scroller == scrollers_.end()) {
    return std::nullopt;
  }
  AreaGeometry geometry;
  geometry.inner_width = width;
  geometry.inner_height = height;
  geometry.scale = shown_.scale > 0 ? shown_.scale : styling.text->Scale();
  AreaState &state = AreaOf(id, *props);
  AreaLayout &layout = LayoutOf(state, *props, geometry, styling);
  const bool focused = interaction_.Focused() == id;
  const double scale = styling.text->Scale();
  double offset = scroller->second.Offset(now) * scale;
  AreaShown laid = layout.LinesIn(
      props->text, offset, height,
      focused ? std::optional(state.editor.Caret()) : std::nullopt);
  if (laid.shift != 0) {
    scroller->second.Shift(laid.shift / scale, now);
    offset = scroller->second.Offset(now) * scale;
  }
  AreaView view;
  view.lines = std::move(laid.lines);
  view.offset = offset;
  view.selection = state.editor.Selection();
  if (focused) {
    AreaLayoutLines lines(layout, props->text);
    view.caret = lines.PlaceOf(state.editor.Caret());
    view.caret_shown =
        state.editor.CaretShown(now, interaction_.KeyboardFocus());
    caret_drawn_ = view.caret_shown;
  }
  return view;
}

void WindowScene::NoteAreas(const ChangedWindow &changed, std::int64_t now) {
  std::erase_if(areas_, [this](const auto &entry) {
    const Node *node = tree_->Find(entry.first);
    return node == nullptr || node->kind != protocol::app::NodeKind::kTextArea;
  });
  for (auto &[id, state] : areas_) {
    if (!IsEnabledIn(*tree_, id)) {
      // Its press is let go of, with the button up (R4).
      state.editor.Release();
    }
  }
  for (const NodeChange &change : changed.nodes) {
    const auto found = areas_.find(change.node);
    if (!change.text || found == areas_.end()) {
      continue;
    }
    const auto &props = std::get<AreaProps>(tree_->Find(change.node)->props);
    AreaState &state = found->second;
    if (props.sets == state.sets) {
      continue;
    }
    // The app set the text: the caret goes to its start, the undo steps go
    // and the area scrolls to the top (R10).
    state.sets = props.sets;
    state.editor.TextSet();
    if (state.layout != nullptr) {
      state.layout->SetText(props.text);
    }
    if (const auto scroller = scrollers_.find(change.node);
        scroller != scrollers_.end()) {
      scroller->second.ScrollBy(-std::numeric_limits<double>::max(), now);
    }
  }
}

bool WindowScene::ScrollersAnimating(std::int64_t now) const {
  return std::ranges::any_of(scrollers_,
                             [now](const auto &entry) {
                               return entry.second.Animating(now);
                             }) ||
         std::ranges::any_of(grids_, [now](const auto &entry) {
           return entry.second.view.X().Animating(now) ||
                  entry.second.view.Y().Animating(now);
         });
}

void WindowScene::FindWantedRows(std::int64_t now) {
  for (auto &[id, tracker] : rows_) {
    const std::optional<RectF> box = layout_.Box(id);
    if (!box) {
      continue;
    }
    const auto &list = std::get<ListProps>(tree_->Find(id)->props);
    const auto scroller = scrollers_.find(id);
    const double offset =
        scroller == scrollers_.end() ? 0 : scroller->second.Offset(now);
    const auto range = tracker.Due(WantedRows(list, offset, box->height),
                                   HeldRows(*tree_, id));
    if (range) {
      wanted_.push_back({id_, id, range->first, range->last});
    }
  }
}

void WindowScene::OnCreate(std::int64_t now, const Styling &styling) {
  motion_.OnCreate(*tree_, now, {styling.theme, variant_});
}

void WindowScene::NoteSetTexts(const ChangedWindow &changed) {
  for (const NodeChange &change : changed.nodes) {
    const auto found = editors_.find(change.node);
    if (!change.text || found == editors_.end()) {
      continue;
    }
    const auto *props =
        std::get_if<FieldProps>(&tree_->Find(change.node)->props);
    if (props != nullptr && props->text != found->second.text) {
      found->second.text = props->text;
      found->second.set_by_app = true;
    }
  }
}

void WindowScene::OnCommit(const Tree &tree, const ChangedWindow &changed,
                           std::int64_t now, const Styling &styling) {
  tree_ = &tree;
  stale_ = true;
  Apply(interaction_.Retain([&tree](NodeId id) { return StateOf(tree, id); }),
        now);
  NoteEvent(now, false);
  std::erase_if(editors_, [&tree](const auto &entry) {
    const Node *node = tree.Find(entry.first);
    return node == nullptr || node->kind != protocol::app::NodeKind::kField;
  });
  NoteSetTexts(changed);
  TrackRows();
  TrackScrollers();
  NoteSizeBoxes();
  NoteGrids(now);
  NoteAreas(changed, now);
  motion_.OnCommit(tree, changed, now, {styling.theme, variant_}, layout_);
}

void WindowScene::RequestFocus(std::optional<NodeId> node) {
  focus_request_ = node;
  stale_ = true;
}

void WindowScene::ScrollToRow(NodeId list, std::uint32_t row) {
  std::erase_if(scroll_requests_,
                [list](const auto &asked) { return asked.first == list; });
  scroll_requests_.emplace_back(list, row);
  stale_ = true;
}

void WindowScene::ScrollToNode(NodeId scroll, NodeId target) {
  std::erase_if(scroll_to_nodes_,
                [scroll](const auto &asked) { return asked.first == scroll; });
  scroll_to_nodes_.emplace_back(scroll, target);
  stale_ = true;
}

// R12: each scroll moves, at once, so that the node's top is at its own, as
// far as its content allows. A scroll or a node that is gone, or a node that
// is no longer inside the scroll, moves nothing. The node's box is from the
// scroll's own top-left, the unscrolled content's.
void WindowScene::ApplyScrollToNodes(std::int64_t now) {
  for (const auto &[scroll, target] : std::exchange(scroll_to_nodes_, {})) {
    const auto found = scrollers_.find(scroll);
    const std::optional<RectF> box = layout_.Box(target);
    if (found == scrollers_.end() || !box || !IsBelow(*tree_, target, scroll)) {
      continue;
    }
    found->second.ScrollBy(box->y - found->second.Offset(now), now);
  }
}

std::vector<protocol::app::TextPointer> WindowScene::TakeTextPointers() {
  return std::exchange(text_pointers_, {});
}

std::vector<protocol::app::FieldFocus> WindowScene::TakeFieldFocus() {
  std::vector<protocol::app::FieldFocus> told;
  for (const FieldFocus &change : std::exchange(field_focus_, {})) {
    told.push_back({id_, change.node, change.focused});
  }
  return told;
}

// Files-app R38: each list scrolls the least that shows its row, which is
// the list's whole row of `row_height` units.
void WindowScene::ApplyScrollRequests(std::int64_t now) {
  for (const auto &[list, row] : std::exchange(scroll_requests_, {})) {
    const Node *node = tree_->Find(list);
    const auto *props =
        node == nullptr ? nullptr : std::get_if<ListProps>(&node->props);
    const auto found = scrollers_.find(list);
    if (props == nullptr || row >= props->rows || found == scrollers_.end()) {
      continue;
    }
    const double top = static_cast<double>(row) * props->row_height;
    found->second.Reveal(top, top + props->row_height, now);
  }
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
  return animating_ || motion_.Running(now) || ScrollersAnimating(now);
}

bool WindowScene::WantsFrame(std::int64_t now) const {
  return stale_ || Animating(now) || CaretDue(now);
}

std::vector<EndedMotion> WindowScene::TakeEnded() {
  return std::exchange(ended_, {});
}

std::optional<FieldShown> WindowScene::ShownField(NodeId id,
                                                  const TextLayout &layout,
                                                  double inner, double scale,
                                                  std::int64_t now) {
  const Node *node = tree_->Find(id);
  const auto *props =
      node == nullptr ? nullptr : std::get_if<FieldProps>(&node->props);
  if (props == nullptr) {
    return std::nullopt;
  }
  // The focused field has an editor to show its caret, at the end of its text.
  const bool focused = interaction_.Focused() == id;
  if (focused) {
    EditorOf(id, *props);
  }
  const auto found = editors_.find(id);
  if (found == editors_.end()) {
    return std::nullopt;
  }
  FieldEditor &editor = found->second.editor;
  const FieldView view{props->text, &layout, scale};
  Editing &editing = found->second;
  if (std::exchange(editing.set_by_app, false)) {
    editor.TextChanged(view);
  }
  // The toolkit moves a field's caret and selection by `set-field-text`: they
  // are the editor's from the props, whenever they differ from those the
  // props last had; a field the worker edits itself leaves the props' as
  // they were (file-tracking R39).
  if (props->caret != editing.caret || props->anchor != editing.anchor) {
    editor.Select(props->caret, props->anchor, view);
    editing.caret = props->caret;
    editing.anchor = props->anchor;
  }
  editor.Settle(view);
  FieldShown shown;
  shown.scroll = editor.Scroll(view, inner);
  shown.caret = editor.Caret();
  shown.selection = editor.Selection();
  shown.caret_shown = editor.CaretShown(now, interaction_.KeyboardFocus());
  if (focused) {
    caret_drawn_ = shown.caret_shown;
  }
  return shown;
}

Region WindowScene::Frame(std::int64_t now, const Styling &styling) {
  LayOutTree(styling);
  UpdateScrollers(now, styling);
  ApplyScrollRequests(now);
  ApplyScrollToNodes(now);
  const StatesOf states = [this](NodeId node) {
    return interaction_.States(node);
  };
  const double scale = styling.text->Scale();
  const FieldsOf fields =
      [this, scale, now](NodeId id, const TextLayout &layout, double inner) {
        return ShownField(id, layout, inner, scale, now);
      };
  caret_drawn_ = false;
  const ScrollsOf scrolls = [this,
                             now](NodeId id) -> std::optional<ScrollShown> {
    const auto found = scrollers_.find(id);
    if (found == scrollers_.end()) {
      return std::nullopt;
    }
    const Scroller &scroller = found->second;
    ScrollShown shown{scroller.Offset(now), scroller.IndicatorOpacity(now),
                      scroller.BarOpacity(now), interaction_.ThumbHovered(id),
                      scroller.Dragging()};
    if (const auto area = areas_.find(id); area != areas_.end()) {
      shown.content = area->second.content;
    }
    return shown;
  };
  const AreasOf areas = [this, now, &styling](NodeId id, double width,
                                              double height) {
    return ShownArea(id, width, height, now, styling);
  };
  const GridsOf grids = [this, now, &styling](NodeId id) {
    return PlaceOfGrid(id, now, styling);
  };
  ResolveFrame(
      FrameInputs{tree_, &layout_, styling.theme, variant_, styling.text,
                  &motion_, now, &states, &fields, &scrolls, &areas, &grids},
      next_);
  NoteEnded(now);
  FindWantedRows(now);
  ResolveShownTooltip(styling, now);
  Region damage = Diff(shown_, next_);
  std::swap(shown_, next_);
  stale_ = false;
  // The commit's focus request, and a first focus that waited for the first
  // frame, are given now, and shown by the next.
  if (const auto asked = std::exchange(focus_request_, std::nullopt)) {
    const std::optional<NodeId> field = *asked;
    Apply(field ? interaction_.RequestFocus(*field, shown_)
                : interaction_.ClearFocus(shown_),
          now);
  }
  Apply(interaction_.OnFrame(shown_), now);
  NoteEvent(now, false);
  return damage;
}

void WindowScene::Draw(DrawList &list, const Region &region) const {
  DrawFrame(list, shown_, region);
}

}  // namespace solibre::display

// ----- Grids (spreadsheet R13 to R24, R33, R34).

namespace solibre::display {

void WindowScene::NoteGrids(std::int64_t now) {
  std::map<NodeId, GridState> kept;
  for (const NodeId id : tree_->Ids()) {
    const auto *props = std::get_if<GridProps>(&tree_->Find(id)->props);
    if (props == nullptr) {
      continue;
    }
    const auto before = grids_.find(id);
    if (before == grids_.end()) {
      kept.emplace(id, GridState(props->rows, props->columns));
      continue;
    }
    GridState state = std::move(before->second);
    if (state.rows != props->rows || state.columns != props->columns) {
      state.rows = props->rows;
      state.columns = props->columns;
      state.editor.Resize(props->rows, props->columns);
      state.view.Resize(props->rows, props->columns, now);
    }
    kept.emplace(id, std::move(state));
  }
  grids_ = std::move(kept);
}

std::vector<protocol::app::GridEvent> WindowScene::TakeGridEvents() {
  return std::exchange(grid_events_, {});
}

std::optional<NodeId> WindowScene::BarOf(NodeId grid) const {
  const Node *node = tree_->Find(grid);
  const auto *props =
      node == nullptr ? nullptr : std::get_if<GridProps>(&node->props);
  if (props == nullptr || props->bar < 0) {
    return std::nullopt;
  }
  return static_cast<NodeId>(props->bar);
}

std::optional<NodeId> WindowScene::FieldOf(const GridState &state, NodeId grid,
                                           GridField field) const {
  return field == GridField::kBar ? BarOf(grid) : state.edit_field;
}

std::string WindowScene::FieldTextOf(std::optional<NodeId> field) const {
  if (!field) {
    return {};
  }
  if (const auto found = editors_.find(*field); found != editors_.end()) {
    return found->second.text;
  }
  const Node *node = tree_->Find(*field);
  const auto *props =
      node == nullptr ? nullptr : std::get_if<FieldProps>(&node->props);
  return props == nullptr ? std::string() : props->text;
}

// Puts a text in a field as an edit of the worker's does, which the owner
// writes into the trees and tells the app of, the caret after it.
void WindowScene::SetFieldText(NodeId field, const std::string &text) {
  const Node *node = tree_->Find(field);
  const auto *props =
      node == nullptr ? nullptr : std::get_if<FieldProps>(&node->props);
  if (props == nullptr) {
    return;
  }
  Editing &editing = editors_.try_emplace(field, *props).first->second;
  editing.text = text;
  editing.set_by_app = true;
  changes_.push_back({field, text});
}

void WindowScene::ApplyGridEffects(NodeId grid, GridState &state,
                                   const GridEffects &effects,
                                   std::int64_t now) {
  for (const GridEvent &event : effects.events) {
    protocol::app::GridEvent told;
    told.window = id_;
    told.node = grid;
    told.serial = event.serial;
    told.kind = static_cast<protocol::app::GridEventKind>(event.kind);
    told.row = event.cell.row;
    told.column = event.cell.column;
    told.in_bar = event.in_bar;
    told.after_input = event.after_input;
    told.text = event.text;
    grid_events_.push_back(std::move(told));
  }
  if (effects.reveal) {
    state.view.Reveal(state.editor.Selected(), now);
  }
  std::optional<NodeId> focus;
  switch (effects.focus) {
    case GridFocus::kNone:
      break;
    case GridFocus::kGrid:
      focus = grid;
      break;
    case GridFocus::kEditField:
      focus = state.edit_field;
      break;
    case GridFocus::kBar:
      focus = BarOf(grid);
      break;
  }
  if (focus) {
    Apply(interaction_.FocusNode(*focus, shown_), now);
  }
  stale_ = stale_ || effects.redraw || effects.reveal;
}

std::optional<NodeId> WindowScene::GridOf(const GridInput &input) const {
  if (input.kind == GridInput::Kind::kKey ||
      input.kind == GridInput::Kind::kPress) {
    return input.node;
  }
  // The grid a field belongs to: the one it is the bar or the edit field of.
  const auto owner = std::ranges::find_if(grids_, [&](const auto &entry) {
    return entry.second.edit_field == input.node ||
           BarOf(entry.first) == input.node;
  });
  if (owner == grids_.end()) {
    return std::nullopt;
  }
  return owner->first;
}

void WindowScene::ApplyGridInput(const GridInput &input, std::int64_t now,
                                 const Styling & /*styling*/) {
  const std::optional<NodeId> owner = GridOf(input);
  if (!owner.has_value()) {
    return;
  }
  const NodeId grid = *owner;
  const auto found = grids_.find(grid);
  if (found == grids_.end()) {
    return;
  }
  GridState &state = found->second;
  GridEffects effects;
  switch (input.kind) {
    case GridInput::Kind::kKey:
      effects = state.editor.Key(input.key, input.text, grid_room_);
      break;
    case GridInput::Kind::kEditKey:
      effects =
          state.editor.EditKey(input.key, FieldTextOf(input.node), grid_room_);
      break;
    case GridInput::Kind::kBarPress:
      effects = state.editor.BarPressed(grid_room_);
      break;
    case GridInput::Kind::kFieldPress:
      effects = state.editor.FieldPressed(
          BarOf(grid) == input.node ? GridField::kBar : GridField::kEditField);
      break;
    case GridInput::Kind::kPress:
      effects = PressGrid(grid, state, input, now);
      break;
  }
  ApplyGridEffects(grid, state, effects, now);
}

// A press on the grid at a place in the window: the cell or header there.
GridEffects WindowScene::PressGrid(NodeId grid, GridState &state,
                                   const GridInput &input, std::int64_t now) {
  const ResolvedNode *node = ShownNode(shown_, grid);
  if (node == nullptr) {
    return {};
  }
  const scene::GridHit hit = scene::CellAt(
      input.x / shown_.scale - node->box.x,
      input.y / shown_.scale - node->box.y, state.view.ScrollX(now),
      state.view.ScrollY(now), state.rows, state.columns);
  const std::optional<GridField> open = state.editor.OpenField();
  const std::string text =
      open ? FieldTextOf(FieldOf(state, grid, *open)) : std::string();
  return state.editor.Press(hit, input.count, text, grid_room_);
}

// The app's `open-edit`: the field holds the app's text and then the pending
// text, and takes the focus (R20, R34).
void WindowScene::OpenGridEdit(NodeId grid, GridState &state,
                               const GridCall &call, std::int64_t now) {
  const GridField asked =
      BarOf(grid) == call.field ? GridField::kBar : GridField::kEditField;
  if (asked == GridField::kEditField) {
    state.edit_field = call.field;
  }
  auto opened = state.editor.OpenEdit(call.cell, asked, call.text, call.seen);
  if (!opened) {
    return;
  }
  if (const auto field = FieldOf(state, grid, opened->field)) {
    SetFieldText(*field, opened->text);
  }
  ApplyGridEffects(grid, state, opened->effects, now);
}

void WindowScene::OnGrid(const GridAnswer &answer, std::int64_t now,
                         const Styling & /*styling*/) {
  NoteGrids(now);
  const auto found = grids_.find(answer.node);
  if (found == grids_.end()) {
    return;
  }
  GridState &state = found->second;
  if (answer.set == GridSet::kSet) {
    state.editor.CellsSet(answer.cells);
  }
  for (const GridCall &call : answer.calls) {
    // A call that would add events past the room the app's outbox has takes
    // no effect, as a key's would not: a stopped app's calls can't make the
    // worker keep events without end (Limits).
    if (grid_room_ == 0) {
      break;
    }
    const std::size_t kept_before = grid_events_.size();
    switch (call.kind) {
      case GridCall::Kind::kSelect:
        ApplyGridEffects(answer.node, state,
                         state.editor.Select(call.cell, call.seen), now);
        break;
      case GridCall::Kind::kOpen:
        OpenGridEdit(answer.node, state, call, now);
        break;
      case GridCall::Kind::kEnd: {
        const std::optional<GridField> open = state.editor.OpenField();
        ApplyGridEffects(
            answer.node, state,
            state.editor.EndEdit(
                open ? FieldTextOf(FieldOf(state, answer.node, *open))
                     : std::string()),
            now);
        break;
      }
    }
    grid_room_ -= std::min(grid_room_, grid_events_.size() - kept_before);
  }
  stale_ = true;
}

std::optional<GridPlace> WindowScene::PlaceOfGrid(NodeId id, std::int64_t now,
                                                  const Styling &styling) {
  const auto found = grids_.find(id);
  const Node *node = tree_->Find(id);
  const auto *props =
      node == nullptr ? nullptr : std::get_if<GridProps>(&node->props);
  if (found == grids_.end() || props == nullptr || props->cells == nullptr) {
    return std::nullopt;
  }
  GridState &state = found->second;
  const double scale = styling.text->Scale();
  const FontId font = ResolveFont(*styling.theme, "");
  const TextMeasure measure = [&](std::string_view text) {
    TextSpec spec;
    spec.text = std::string(text);
    spec.font = font;
    return styling.text->MaxContent(spec).width / scale;
  };
  GridPlace place;
  place.shown =
      state.view.Shown(*props->cells, state.editor, measure, scale, now);
  place.edit_field = state.edit_field;
  place.bar = BarOf(id);
  place.open = state.editor.OpenField();
  if (place.open == GridField::kEditField) {
    place.edit = state.view.EditFieldBox(state.editor.Selected(), now);
  }
  return place;
}

}  // namespace solibre::display
