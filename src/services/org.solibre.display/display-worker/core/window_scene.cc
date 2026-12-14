#include "window_scene.h"

#include <algorithm>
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

#include "area_editor.h"
#include "area_layout.h"
#include "area_layout_lines.h"
#include "area_lines.h"
#include "field_editor.h"
#include "interaction.h"
#include "layout.h"
#include "motion.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "rows.h"
#include "scene/values.h"
#include "scene_draw.h"
#include "scene_tree.h"
#include "scroller.h"
#include "text_keys.h"
#include "text_layout.h"
#include "tokens.h"

namespace solibre::display {
namespace {

bool IsPageKey(TextCommand key) {
  return key == TextCommand::kPageUp || key == TextCommand::kPageDown;
}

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
  } else if (const auto *area = std::get_if<AreaProps>(&node->props)) {
    enabled = area->enabled;
  } else if (const auto *flipper = std::get_if<SwitchProps>(&node->props)) {
    enabled = flipper->enabled;
  } else if (const auto *slider = std::get_if<SliderProps>(&node->props)) {
    enabled = slider->enabled;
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
  slides_.insert(slides_.end(), effects.slides.begin(), effects.slides.end());
  pointers_.insert(pointers_.end(), effects.pointers.begin(),
                   effects.pointers.end());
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
  }
  NoteEvent(now, true);
}

bool WindowScene::OnKey(const protocol::worker::Key &key, std::int64_t now,
                        const Styling &styling) {
  const Effects effects =
      interaction_.OnKey(KeyInput{key.keysym, key.text, key.pressed}, shown_);
  ApplyEdits(effects, now, styling);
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
  // A wheel with Shift held and no `dx` scrolls across by its `dy` (R6).
  const bool sideways =
      event.source == protocol::worker::ScrollSource::kWheel && event.dx == 0 &&
      interaction_.ShiftHeld();
  ScrollAxis(false, event, sideways ? 0 : event.dy, now);
  ScrollAxis(true, event, sideways ? event.dy : event.dx, now);
}

Scroller *WindowScene::ScrollerOf(NodeId id, bool across) {
  auto &scrollers = across ? across_ : scrollers_;
  const auto found = scrollers.find(id);
  return found == scrollers.end() ? nullptr : &found->second;
}

void WindowScene::ScrollAxis(bool across, const protocol::worker::Scroll &event,
                             std::int32_t amount, std::int64_t now) {
  if (amount == 0) {
    return;
  }
  const bool finger = event.source == protocol::worker::ScrollSource::kFinger;
  std::optional<NodeId> &gesture = across ? gesture_across_ : gesture_;
  // A finger's gesture stays with the scroll it began on.
  std::optional<NodeId> target = finger ? gesture : std::nullopt;
  for (const NodeId id : HeldScrollTargets()) {
    const Scroller *scroller = ScrollerOf(id, across);
    if (!target && scroller != nullptr && scroller->CanMove(amount, now)) {
      target = id;
    }
  }
  if (!target) {
    return;
  }
  if (finger) {
    gesture = target;
  }
  ScrollerOf(*target, across)->OnScroll(event.source, amount, false, now);
  stale_ = true;
}

// A finger's lift goes to the scroll it moved, wherever the pointer is.
void WindowScene::LiftFinger(const protocol::worker::Scroll &event,
                             std::int64_t now) {
  if (const auto moved =
          gesture_ ? scrollers_.find(*gesture_) : scrollers_.end();
      moved != scrollers_.end()) {
    moved->second.OnScroll(event.source, 0, true, now);
    stale_ = true;
  }
  gesture_.reset();
  if (const auto moved =
          gesture_across_ ? across_.find(*gesture_across_) : across_.end();
      moved != across_.end()) {
    moved->second.OnScroll(event.source, 0, true, now);
    stale_ = true;
  }
  gesture_across_.reset();
}

void WindowScene::OnTime(std::int64_t now) {
  for (auto &entry : scrollers_) {
    entry.second.OnTime(now);
  }
  for (auto &entry : across_) {
    entry.second.OnTime(now);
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
  Scroller *scroller = ScrollerOf(call.node, call.across);
  const ResolvedNode *node = ShownNode(shown_, call.node);
  if (scroller == nullptr || node == nullptr) {
    return;
  }
  const double from = call.across ? node->box.x : node->box.y;
  CallBar(*scroller, call, call.y / shown_.scale - from, now);
  stale_ = true;
}

// The scrolls under the pointer in the shown frame that the committed tree
// still holds: the frame can be older than the tree (R46's pacing).
std::vector<NodeId> WindowScene::HeldScrollTargets() const {
  std::vector<NodeId> targets = interaction_.ScrollTargets(shown_);
  std::erase_if(targets,
                [this](NodeId id) { return !scrollers_.contains(id); });
  return targets;
}

void WindowScene::StopGlides(std::int64_t now) {
  for (const NodeId id : HeldScrollTargets()) {
    scrollers_.find(id)->second.StopGlide(now);
    if (Scroller *across = ScrollerOf(id, true)) {
      across->StopGlide(now);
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
    if (const auto due = entry.second.NextDeadline(now)) {
      next = next ? std::min(*next, *due) : *due;
    }
  }
  for (const auto &entry : across_) {
    if (const auto due = entry.second.NextDeadline(now)) {
      next = next ? std::min(*next, *due) : *due;
    }
  }
  for (const auto &entry : areas_) {
    if (const auto due = entry.second.editor.NextDeadline()) {
      next = next ? std::min(*next, *due) : *due;
    }
  }
  return next;
}

void WindowScene::OnFocus(bool focused, std::int64_t now) {
  Apply(interaction_.OnFocus(focused, shown_), now);
  NoteEvent(now, true);
}

FieldEditor &WindowScene::EditorOf(NodeId id, const FieldProps &props) {
  return editors_
      .try_emplace(id, Editing{FieldEditor(props.text.size()), props.text})
      .first->second.editor;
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

std::vector<SliderChange> WindowScene::TakeSlides() {
  return std::exchange(slides_, {});
}

std::vector<protocol::app::Pointer> WindowScene::TakePointers() {
  return std::exchange(pointers_, {});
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

namespace {

// The scrollers of the nodes `wanted` accepts, each the one it had or a new
// one.
template <typename Tree, typename Wanted>
std::map<NodeId, Scroller> KeptScrollers(const Tree &tree,
                                         std::map<NodeId, Scroller> &before,
                                         Wanted wanted) {
  std::map<NodeId, Scroller> kept;
  for (const NodeId id : tree.Ids()) {
    if (wanted(tree.Find(id)->kind)) {
      const auto old = before.find(id);
      kept.emplace(id,
                   old == before.end() ? Scroller{} : std::move(old->second));
    }
  }
  return kept;
}

}  // namespace

void WindowScene::TrackScrollers() {
  scrollers_ =
      KeptScrollers(*tree_, scrollers_, [](protocol::app::NodeKind kind) {
        return kind == protocol::app::NodeKind::kScroll ||
               kind == protocol::app::NodeKind::kList ||
               kind == protocol::app::NodeKind::kTextArea;
      });
  if (gesture_ && !scrollers_.contains(*gesture_)) {
    gesture_.reset();
  }
  across_ = KeptScrollers(*tree_, across_, [](protocol::app::NodeKind kind) {
    return kind == protocol::app::NodeKind::kScroll;
  });
  if (gesture_across_ && !across_.contains(*gesture_across_)) {
    gesture_across_.reset();
  }
}

void WindowScene::UpdateScrollers(std::int64_t now, const Styling &styling) {
  const Theme &theme = *styling.theme;
  const ScrollTiming timing{
      ResolveDuration(theme, scene::Quantity{"motion.scroll", 0}),
      ResolveDuration(theme, scene::Quantity{"motion.fade", 0})};
  for (auto &[id, scroller] : across_) {
    scroller.SetTiming(timing);
    const std::optional<RectF> box = layout_.Box(id);
    if (const std::optional<double> content = layout_.ContentWidth(id);
        box && content) {
      scroller.SetExtent(box->width, *content, now);
    }
  }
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
}

// ----- Text areas (R2 to R10, R45).

WindowScene::AreaState &WindowScene::AreaOf(NodeId id, const AreaProps &props) {
  const auto [found, made] = areas_.try_emplace(id);
  if (made) {
    found->second.sets = props.sets;
  }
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
  if (auto change = RunAreaEdit(edit, *context, now)) {
    area_changes_.push_back({edit.node, *std::move(change)});
  } else {
    RevealCaret(edit.node, *context->state, *context->props, context->geometry,
                now);
  }
  stale_ = true;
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
    const auto &props = std::get<AreaProps>(tree_->Find(id)->props);
    if (!props.enabled) {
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
  const auto animating = [now](const auto &entry) {
    return entry.second.Animating(now);
  };
  return std::ranges::any_of(scrollers_, animating) ||
         std::ranges::any_of(across_, animating);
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
  interaction_.Retain([&tree](NodeId id) { return StateOf(tree, id); });
  NoteEvent(now, false);
  std::erase_if(editors_, [&tree](const auto &entry) {
    const Node *node = tree.Find(entry.first);
    return node == nullptr || node->kind != protocol::app::NodeKind::kField;
  });
  NoteSetTexts(changed);
  TrackRows();
  TrackScrollers();
  KeepCenters(now, styling);
  NoteAreas(changed, now);
  motion_.OnCommit(tree, changed, now, {styling.theme, variant_}, layout_);
}

namespace {

// An offset along one axis that keeps the content's point at the view's
// center there when the content goes from `was` to `is` long and the view from
// `was_view` to `is_view`: a content no longer than its view is centered
// (image-editor R21).
double CenteredOffset(double offset, double was, double was_view, double is,
                      double is_view) {
  if (was <= 0) {
    return offset;
  }
  const double point = was > was_view ? offset + was_view / 2 : was / 2;
  const double kept = std::clamp(point, 0.0, was) * is / was;
  return std::clamp(kept - is_view / 2, 0.0, std::max(0.0, is - is_view));
}

// One axis of a scroll node's view and content, before a layout and after.
struct Axis {
  double was_view = 0;
  double was_content = 0;
  double is_view = 0;
  double is_content = 0;
};

// A node's two axes, down then across, when both layouts give them.
struct Axes {
  Axis down;
  Axis across;
};

std::optional<Axes> AxesOf(const Layout &was, const Layout &is, NodeId id) {
  const std::optional<RectF> was_box = was.Box(id);
  const std::optional<RectF> is_box = is.Box(id);
  const std::optional<double> was_height = was.ContentHeight(id);
  const std::optional<double> was_width = was.ContentWidth(id);
  const std::optional<double> is_height = is.ContentHeight(id);
  const std::optional<double> is_width = is.ContentWidth(id);
  if (!was_box || !is_box || !was_height || !was_width || !is_height ||
      !is_width) {
    return std::nullopt;
  }
  return Axes{{was_box->height, *was_height, is_box->height, *is_height},
              {was_box->width, *was_width, is_box->width, *is_width}};
}

// Moves the scroller's offset so the content's point at the view's center
// stays there, as the view and content change.
void Recenter(Scroller &scroller, const Axis &axis, std::int64_t now) {
  const double offset =
      CenteredOffset(scroller.Offset(now), axis.was_content, axis.was_view,
                     axis.is_content, axis.is_view);
  scroller.SetExtent(axis.is_view, axis.is_content, now);
  scroller.ScrollBy(offset - scroller.Offset(now), now);
}

}  // namespace

// At a commit that changes the size of a `keep-center` scroll's content, each
// axis's offset is scaled so the content's point at the view's center stays
// there (image-editor R21).
void WindowScene::KeepCenters(std::int64_t now, const Styling &styling) {
  const auto keeps = [this](NodeId id) {
    const auto *scroll = std::get_if<ScrollProps>(&tree_->Find(id)->props);
    return scroll != nullptr && scroll->keep_center;
  };
  const std::vector<NodeId> ids = tree_->Ids();
  if (!std::ranges::any_of(ids, keeps)) {
    return;
  }
  const Layout next = LayOut(*tree_, size_, *styling.theme, *styling.text);
  for (const NodeId id : ids) {
    Scroller *down = ScrollerOf(id, false);
    Scroller *across = ScrollerOf(id, true);
    if (!keeps(id) || down == nullptr || across == nullptr) {
      continue;
    }
    const std::optional<Axes> axes = AxesOf(layout_, next, id);
    if (!axes || (axes->down.was_content == axes->down.is_content &&
                  axes->across.was_content == axes->across.is_content)) {
      continue;
    }
    Recenter(*down, axes->down, now);
    Recenter(*across, axes->across, now);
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
  if (std::exchange(found->second.set_by_app, false)) {
    editor.TextChanged(view);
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
  layout_ = LayOut(*tree_, size_, *styling.theme, *styling.text);
  UpdateScrollers(now, styling);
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
                      scroller.BarOpacity(now),
                      interaction_.ThumbHovered(id, false),
                      scroller.Dragging()};
    if (const auto across = across_.find(id); across != across_.end()) {
      shown.across_offset = across->second.Offset(now);
      shown.across_bar = across->second.BarOpacity(now);
      shown.across_thumb_hover = interaction_.ThumbHovered(id, true);
      shown.across_thumb_pressed = across->second.Dragging();
    }
    if (const auto area = areas_.find(id); area != areas_.end()) {
      shown.content = area->second.content;
    }
    return shown;
  };
  const AreasOf areas = [this, now, &styling](NodeId id, double width,
                                              double height) {
    return ShownArea(id, width, height, now, styling);
  };
  ResolveFrame(
      FrameInputs{tree_, &layout_, styling.theme, variant_, styling.text,
                  &motion_, now, &states, &fields, &scrolls, &areas},
      next_);
  // What ended is shown at its committed value from the next frame on.
  for (const EndedMotion &ended : motion_.Ended(now)) {
    ended_.push_back(ended);
  }
  animating_ = motion_.Running(now) || ScrollersAnimating(now);
  FindWantedRows(now);
  Region damage = Diff(shown_, next_);
  std::swap(shown_, next_);
  stale_ = false;
  // A first focus that waited for the first frame is given now, and shown by
  // the next.
  Apply(interaction_.OnFrame(shown_), now);
  NoteEvent(now, false);
  return damage;
}

void WindowScene::Draw(DrawList &list, const Region &region) const {
  DrawFrame(list, shown_, region);
}

}  // namespace solibre::display
