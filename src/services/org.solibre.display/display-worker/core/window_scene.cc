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
#include "drawn_text.h"
#include "field_drawing.h"
#include "frame.h"
#include "grid_view.h"
#include "number_fit.h"
#include "scene/grid_geometry.h"

#include "interaction.h"
#include "layout.h"
#include "motion.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "rows.h"
#include "scene/area_layout.h"
#include "scene/area_layout_lines.h"
#include "scene/grid_keys.h"
#include "scene/text_layout.h"
#include "scene/theme_fonts.h"
#include "scene/values.h"
#include "scene_draw.h"
#include "scene_tree.h"
#include "scroller.h"
#include "tokens.h"
#include "tooltip.h"

namespace solibre::display {
namespace {

// The text input's event times are milliseconds, the scene's microseconds.
constexpr std::uint64_t kMicrosPerMilli = 1000;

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

// The buttons the box at `id` takes of a press begun before the commit: none
// for a node the commit removed, though another may have its id now.
std::uint8_t ButtonsHeldOn(const Tree &tree, const ChangedWindow &changed,
                           NodeId id) {
  const Node *node = tree.Find(id);
  if (node == nullptr || changed.removed.contains(id)) {
    return 0;
  }
  // A divider takes the left button while it is enabled, which `StateOf`
  // says.
  if (std::holds_alternative<DividerProps>(node->props)) {
    return 1;
  }
  const auto *box = std::get_if<BoxProps>(&node->props);
  return box == nullptr ? 0 : box->pointer_buttons;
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

}  // namespace

WindowScene::WindowScene(WindowId id, const Tree &tree)
    : id_(id),
      tree_(&tree),
      size_{.width = static_cast<double>(tree.Width()),
            .height = static_cast<double>(tree.Height())},
      interaction_(id) {
  TrackRows();
  TrackScrollers();
  NoteGrids(0);
}

namespace {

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

// Reveals the span `length` long from `from` in the scroller's content, and
// gives the offset then shown: 0 where the node has no scroller on this axis.
double RevealOn(Scroller *scroller, double from, double length,
                std::int64_t now) {
  if (scroller == nullptr) {
    return 0;
  }
  scroller->Reveal(from, from + length, now);
  return scroller->Offset(now);
}

bool KeepsCenter(const Tree &tree, NodeId id) {
  const Node *node = tree.Find(id);
  const auto *props =
      node == nullptr ? nullptr : std::get_if<ScrollProps>(&node->props);
  return props != nullptr && props->keep_center;
}

// Whether the content has another size than the scroller had before it: one
// new scroller had none.
bool Resized(const Scroller *scroller, std::optional<double> content) {
  return scroller != nullptr && content && scroller->Content() != 0 &&
         scroller->Content() != *content;
}

bool Overflows(std::optional<double> content, double node) {
  return content && *content > node;
}

void Extend(Scroller &scroller, double node, double content, bool keep,
            std::int64_t now) {
  if (keep) {
    scroller.KeepCenter(node, content, now);
  } else {
    scroller.SetExtent(node, content, now);
  }
}

}  // namespace

template <typename Self, typename Visit>
void WindowScene::VisitScrollers(Self &self, const Visit &visit) {
  for (auto &entry : self.scrollers_) {
    visit(entry.second);
  }
  for (auto &entry : self.across_) {
    visit(entry.second);
  }
  for (auto &entry : self.grids_) {
    visit(entry.second.view.X());
    visit(entry.second.view.Y());
  }
}

template <typename Self>
auto WindowScene::ScrollersOf(Self &self, NodeId id) {
  using Found = decltype(&self.scrollers_.find(id)->second);
  if (const auto grid = self.grids_.find(id); grid != self.grids_.end()) {
    return Scrollers<Found>{.across = &grid->second.view.X(),
                            .down = &grid->second.view.Y()};
  }
  const auto down = self.scrollers_.find(id);
  if (down == self.scrollers_.end()) {
    return Scrollers<Found>{.across = nullptr, .down = nullptr};
  }
  const auto across = self.across_.find(id);
  return Scrollers<Found>{
      .across = across == self.across_.end() ? nullptr : &across->second,
      .down = &down->second};
}

void WindowScene::ApplyEdits(const Effects &effects, std::int64_t now,
                             const Styling &styling) {
  for (const AreaEdit &edit : effects.area_edits) {
    EditArea(edit, now, styling);
  }
  for (const GridInput &input : effects.grid_inputs) {
    ApplyGridInput(input, now);
  }
  Apply(effects, now);
}

void WindowScene::Apply(const Effects &effects, std::int64_t now) {
  for (const protocol::app::Region &region : effects.events) {
    events_.push_back(region);
  }
  flips_.insert(flips_.end(), effects.flips.begin(), effects.flips.end());
  for (const FieldFocus &change : effects.field_focus) {
    if (change.area) {
      area_focus_.push_back(
          {.window = id_, .node = change.node, .focused = change.focused});
    } else {
      field_focus_.push_back(change);
    }
  }
  text_pointers_.insert(text_pointers_.end(), effects.text_pointers.begin(),
                        effects.text_pointers.end());
  box_pointers_.insert(box_pointers_.end(), effects.box_pointers.begin(),
                       effects.box_pointers.end());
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
  const Effects effects = interaction_.OnKey(
      KeyInput{.keysym = key.keysym, .text = key.text, .pressed = key.pressed},
      shown_);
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
  if (event.dx == 0 && event.dy == 0) {
    return;
  }
  const protocol::worker::Scroll turned = ShiftedAcross(event);
  const std::optional<NodeId> target = ScrollTarget(turned, now);
  if (!target) {
    return;
  }
  if (finger) {
    gesture_ = target;
  }
  ScrollNode(*target, turned, now);
  stale_ = true;
}

// With Shift held, a wheel that turns only down turns across instead, while a
// node that scrolls both ways is under the pointer (R22).
protocol::worker::Scroll WindowScene::ShiftedAcross(
    protocol::worker::Scroll event) const {
  const bool shifted = event.source == protocol::worker::ScrollSource::kWheel &&
                       event.dx == 0 &&
                       (event.modifiers & kShiftProtocolBit) != 0;
  if (shifted && std::ranges::any_of(HeldScrollTargets(), [this](NodeId id) {
        return ScrollersOf(*this, id).across != nullptr;
      })) {
    event.dx = std::exchange(event.dy, 0);
  }
  return event;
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

// Scrolls the grid or the scroll, across where it can and down.
void WindowScene::ScrollNode(NodeId id, const protocol::worker::Scroll &event,
                             std::int64_t now) {
  const auto [across, down] = ScrollersOf(*this, id);
  if (down != nullptr) {
    ScrollBothWays(across, *down, event.source, event.dx, event.dy, false, now);
  }
}

// Whether the scroll or grid can move for the event, by either axis.
bool WindowScene::CanScroll(NodeId id, const protocol::worker::Scroll &event,
                            std::int64_t now) const {
  const auto [across, down] = ScrollersOf(*this, id);
  return (across != nullptr && across->CanMove(event.dx, now)) ||
         (down != nullptr && down->CanMove(event.dy, now));
}

// A finger's lift goes to the scroll it moved, wherever the pointer is.
void WindowScene::LiftFinger(const protocol::worker::Scroll &event,
                             std::int64_t now) {
  if (gesture_) {
    const auto [across, down] = ScrollersOf(*this, *gesture_);
    if (down != nullptr) {
      ScrollBothWays(across, *down, event.source, 0, 0, true, now);
      stale_ = true;
    }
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
  VisitScrollers(*this, [now](Scroller &scroller) { scroller.OnTime(now); });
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
      // The selection runs to the line the scroll made the first or last
      // shown: the app's text input is told as a drag there.
      const auto place = DrawnText::PlaceOfPress(*state.layout, props.text,
                                                 state.editor.AutoScrolledTo());
      protocol::app::TextPointer drag;
      drag.window = id_;
      drag.node = id;
      drag.kind = protocol::app::TextPointerKind::kDrag;
      drag.paragraph = place.paragraph;
      drag.x = static_cast<std::int32_t>(std::lround(place.x));
      drag.y = static_cast<std::int32_t>(std::lround(place.y));
      drag.serial = props.serial;
      drag.count = 1;
      drag.time = static_cast<std::uint64_t>(now) / kMicrosPerMilli;
      text_pointers_.push_back(drag);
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
  const auto [across, down] = ScrollersOf(*this, call.node);
  Scroller *const bar = call.horizontal ? across : down;
  if (bar == nullptr || node == nullptr) {
    return;
  }
  const double along = call.horizontal ? call.x / shown_.scale - node->box.x
                                       : call.y / shown_.scale - node->box.y;
  CallBar(*bar, call, along, now);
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
    const auto [across, down] = ScrollersOf(*this, id);
    for (Scroller *scroller : {across, down}) {
      if (scroller != nullptr) {
        scroller->StopGlide(now);
      }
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
    const auto [across, down] = ScrollersOf(*this, frame);
    const std::optional<RectF> box = layout_.Box(frame);
    if (down == nullptr || !box) {
      return;
    }
    const double shown_x = RevealOn(across, rect->x, rect->width, now);
    const double shown_y = RevealOn(down, rect->y, rect->height, now);
    stale_ = true;
    // Where the rectangle is in the frame that holds this one.
    rect = RectF{.x = box->x + rect->x - shown_x,
                 .y = box->y + rect->y - shown_y,
                 .width = rect->width,
                 .height = rect->height};
    current = frame;
  }
}

std::optional<std::int64_t> WindowScene::NextDeadline(std::int64_t now) const {
  std::optional<std::int64_t> next = NextBlink(now);
  VisitScrollers(*this, [&next, now](const Scroller &scroller) {
    next = Earlier(next, scroller.NextDeadline(now));
  });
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

FieldDrawing &WindowScene::DrawingOf(NodeId id, const FieldProps &props) {
  return field_states_.try_emplace(id, props).first->second.drawing;
}

const FieldDrawing *WindowScene::FocusedDrawing() const {
  const std::optional<NodeId> focused = interaction_.Focused();
  if (!focused) {
    return nullptr;
  }
  const auto found = field_states_.find(*focused);
  return found == field_states_.end() ? nullptr : &found->second.drawing;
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

void WindowScene::BlinkDrawingOf(NodeId id, bool takes_focus,
                                 std::int64_t now) {
  const Node *node = tree_->Find(id);
  const auto restart = [takes_focus, now](auto &drawing) {
    if (takes_focus) {
      drawing.TakeFocus(now);
    } else {
      drawing.Touch(now);
    }
  };
  if (const auto *props = std::get_if<FieldProps>(&node->props)) {
    restart(DrawingOf(id, *props));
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
      BlinkDrawingOf(*focused, takes, now);
    }
  }
  blinking_ = focused;
  blinking_keyboard_ = keyboard;
}

std::optional<std::int64_t> WindowScene::NextBlink(std::int64_t now) const {
  if (const AreaState *area = FocusedArea()) {
    return area->editor.NextBlink(now, interaction_.KeyboardFocus());
  }
  const FieldDrawing *drawing = FocusedDrawing();
  if (drawing == nullptr) {
    return std::nullopt;
  }
  return drawing->NextBlink(now, interaction_.KeyboardFocus());
}

bool WindowScene::CaretDue(std::int64_t now) const {
  if (const AreaState *area = FocusedArea()) {
    return area->editor.CaretShown(now, interaction_.KeyboardFocus()) !=
           caret_drawn_;
  }
  const FieldDrawing *drawing = FocusedDrawing();
  return drawing != nullptr &&
         drawing->CaretShown(now, interaction_.KeyboardFocus()) != caret_drawn_;
}

std::optional<protocol::worker::CursorShape> WindowScene::TakeCursor() {
  using Shape = protocol::worker::CursorShape;
  // A held divider keeps its resize cursor wherever the pointer goes
  // (controls-state-in-app-part-1 R3).
  const std::optional<NodeId> held = interaction_.HeldBox();
  const ResolvedNode *node = held ? ShownNode(shown_, *held) : nullptr;
  if (node == nullptr || node->kind != protocol::app::NodeKind::kDivider) {
    const std::optional<NodeId> hovered = interaction_.Hovered();
    node = hovered ? ShownNode(shown_, *hovered) : nullptr;
  }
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
      box_sizes_.push_back({.window = id_,
                            .node = id,
                            .width = size.first,
                            .height = size.second});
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
    told.push_back({.window = id_, .node = *hover_told_, .inside = false});
  }
  if (now) {
    told.push_back({.window = id_, .node = *now, .inside = true});
  }
  hover_told_ = now;
  return told;
}

void WindowScene::ForgetCursor() {
  cursor_ = protocol::worker::CursorShape::kArrow;
}

void WindowScene::ForgetPresses(std::int64_t now, const Styling &styling) {
  ApplyEdits(interaction_.ForgetPresses(shown_), now, styling);
}

std::vector<NodeId> WindowScene::TakeFlips() {
  return std::exchange(flips_, {});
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
  std::map<NodeId, Scroller> across;
  const auto keep = [](std::map<NodeId, Scroller> &from,
                       std::map<NodeId, Scroller> &to, NodeId id) {
    const auto before = from.find(id);
    to.emplace(id,
               before == from.end() ? Scroller{} : std::move(before->second));
  };
  for (const NodeId id : tree_->Ids()) {
    const Node &node = *tree_->Find(id);
    if (node.kind == protocol::app::NodeKind::kScroll ||
        node.kind == protocol::app::NodeKind::kList ||
        node.kind == protocol::app::NodeKind::kTextArea) {
      keep(scrollers_, kept, id);
    }
    if (const auto *scroll = std::get_if<ScrollProps>(&node.props);
        scroll != nullptr && scroll->axes == protocol::app::ScrollAxes::kBoth) {
      keep(across_, across, id);
    }
  }
  scrollers_ = std::move(kept);
  across_ = std::move(across);
  if (gesture_ && !scrollers_.contains(*gesture_)) {
    gesture_.reset();
  }
}

void WindowScene::UpdateScrollers(std::int64_t now, const Styling &styling) {
  const Theme &theme = *styling.theme;
  const ScrollTiming timing{
      .ease_ms = ResolveDuration(
          theme, scene::Quantity{.name = "motion.scroll", .number = 0}),
      .fade_ms = ResolveDuration(
          theme, scene::Quantity{.name = "motion.fade", .number = 0})};
  VisitScrollers(*this,
                 [&timing](Scroller &scroller) { scroller.SetTiming(timing); });
  const ViewUpdate update{
      .bar = ResolveSpacing(
          theme, scene::Quantity{.name = "scroll.bar.width", .number = 0}),
      .committed = std::exchange(committed_, false),
      .now = now};
  for (auto &[id, scroller] : scrollers_) {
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
    } else {
      UpdateViewExtents(id, scroller, *box, update);
    }
  }
  for (auto &[id, state] : grids_) {
    if (const std::optional<RectF> box = layout_.Box(id)) {
      state.view.SetBox(box->width, box->height, now);
    }
  }
}

void WindowScene::UpdateViewExtents(NodeId id, Scroller &down, const RectF &box,
                                    const ViewUpdate &update) {
  const auto found = across_.find(id);
  Scroller *const across = found == across_.end() ? nullptr : &found->second;
  const std::optional<double> height = layout_.ContentHeight(id);
  const std::optional<double> width = layout_.ContentWidth(id);
  // Either axis's new content size keeps the center on both (R23).
  const bool keep = update.committed && KeepsCenter(*tree_, id) &&
                    (Resized(&down, height) || Resized(across, width));
  if (height) {
    Extend(down, box.height, *height, keep, update.now);
  }
  // With both bars each track stops short of the other (R21).
  down.SetCorner(Overflows(width, box.width) ? update.bar : 0);
  if (across != nullptr && width) {
    Extend(*across, box.width, *width, keep, update.now);
    across->SetCorner(Overflows(height, box.height) ? update.bar : 0);
  }
}

// ----- Text areas (R2 to R10, R45).

WindowScene::AreaState &WindowScene::AreaOf(NodeId id, const AreaProps &props) {
  const auto [found, made] = areas_.try_emplace(id);
  if (made) {
    found->second.sets = props.sets;
    found->second.serial = props.serial;
    found->second.editor.Select(props.caret, props.anchor);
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
  geometry.origin = {.x = (box.x + left) * scale, .y = (box.y + top) * scale};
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

double WindowScene::RevealCaret(NodeId id, const AreaProps &props,
                                AreaState &state, double offset, double height,
                                std::int64_t now) {
  const auto scroller = scrollers_.find(id);
  if (scroller == scrollers_.end()) {
    return offset;
  }
  AreaLayoutLines lines(*state.layout, props.text);
  const auto target = state.editor.Reveal(offset, height, lines);
  if (!target) {
    return offset;
  }
  scroller->second.ScrollBy((*target - offset) / state.scale, now);
  return scroller->second.Offset(now) * state.scale;
}

void WindowScene::NoteViewport(NodeId id, AreaState &state,
                               const AreaProps &props, double width,
                               double height, double offset) {
  constexpr double kMostPixels = 65536;
  const auto span = state.layout->LaidSpanAt(props.text, offset);
  protocol::app::TextViewport viewport;
  viewport.window = id_;
  viewport.node = id;
  viewport.width = static_cast<std::int32_t>(std::min(width, kMostPixels));
  viewport.height = static_cast<std::int32_t>(std::min(height, kMostPixels));
  viewport.top_paragraph = span.start;
  viewport.top_y = static_cast<std::int32_t>(std::lround(offset - span.top));
  viewport.serial = props.serial;
  const auto &told = state.told;
  if (told && told->width == viewport.width &&
      told->height == viewport.height &&
      told->top_paragraph == viewport.top_paragraph &&
      told->top_y == viewport.top_y && told->serial == viewport.serial) {
    return;
  }
  state.told = viewport;
  std::erase_if(text_viewports_, [id](const protocol::app::TextViewport &old) {
    return old.node == id;
  });
  text_viewports_.push_back(viewport);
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

void WindowScene::EditArea(const AreaEdit &edit, std::int64_t now,
                           const Styling &styling) {
  const auto context = ContextOf(edit.node, styling);
  if (!context) {
    return;
  }
  AreaState &state = *context->state;
  const AreaGeometry &geometry = context->geometry;
  const double offset = context->scroller->Offset(now) * geometry.scale;
  const PointF at{.x = edit.x - geometry.origin.x,
                  .y = edit.y - geometry.origin.y + offset};
  protocol::app::TextPointer pointer;
  pointer.window = id_;
  pointer.node = edit.node;
  pointer.count = 1;
  pointer.modifiers = edit.modifiers;
  pointer.time = edit.time / kMicrosPerMilli;
  pointer.serial = context->props->serial;
  switch (edit.kind) {
    case AreaEdit::Kind::kPress:
      pointer.kind = protocol::app::TextPointerKind::kPress;
      state.editor.Hold(at);
      break;
    case AreaEdit::Kind::kDrag:
      pointer.kind = protocol::app::TextPointerKind::kDrag;
      state.editor.Track(at, offset, geometry.inner_height, now);
      break;
    case AreaEdit::Kind::kRelease:
      pointer.kind = protocol::app::TextPointerKind::kRelease;
      state.editor.Release();
      break;
  }
  if (edit.kind != AreaEdit::Kind::kRelease) {
    const auto place =
        DrawnText::PlaceOfPress(*context->layout, context->props->text, at);
    pointer.paragraph = place.paragraph;
    pointer.x = static_cast<std::int32_t>(std::lround(place.x));
    pointer.y = static_cast<std::int32_t>(std::lround(place.y));
  }
  text_pointers_.push_back(pointer);
  stale_ = true;
}

std::vector<protocol::app::TextViewport> WindowScene::TakeTextViewports() {
  return std::exchange(text_viewports_, {});
}

std::vector<protocol::app::TextFocus> WindowScene::TakeAreaFocus() {
  return std::exchange(area_focus_, {});
}

const WindowScene::AreaState *WindowScene::FocusedArea() const {
  const std::optional<NodeId> focused = interaction_.Focused();
  const auto found = focused ? areas_.find(*focused) : areas_.end();
  return found == areas_.end() ? nullptr : &found->second;
}

std::optional<ScrollShown> WindowScene::ShownScroll(NodeId id,
                                                    std::int64_t now) const {
  const auto found = scrollers_.find(id);
  if (found == scrollers_.end()) {
    return std::nullopt;
  }
  ScrollShown shown{.y = ShownAxis(id, ScrollAxis::kY, found->second, now)};
  if (const auto across = across_.find(id); across != across_.end()) {
    shown.x = ShownAxis(id, ScrollAxis::kX, across->second, now);
  }
  if (const auto area = areas_.find(id); area != areas_.end()) {
    shown.content = area->second.content;
  }
  return shown;
}

ScrollAxisShown WindowScene::ShownAxis(NodeId id, ScrollAxis axis,
                                       const Scroller &scroller,
                                       std::int64_t now) const {
  return {.offset = scroller.Offset(now),
          .indicator = scroller.IndicatorOpacity(now),
          .bar = scroller.BarOpacity(now),
          .thumb_hover = interaction_.ThumbHovered(id, axis),
          .thumb_pressed = scroller.Dragging()};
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
  if (std::exchange(state.reveal, false)) {
    offset = RevealCaret(id, *props, state, offset, height, now);
  }
  AreaShown laid = layout.LinesIn(
      props->text, offset, height,
      focused ? std::optional(state.editor.Caret()) : std::nullopt);
  if (laid.shift != 0) {
    scroller->second.Shift(laid.shift / scale, now);
    offset = scroller->second.Offset(now) * scale;
  }
  NoteViewport(id, state, *props, width, height, offset);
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
    NoteAreaChange(change.node,
                   std::get<AreaProps>(tree_->Find(change.node)->props),
                   found->second, now);
  }
}

void WindowScene::NoteAreaChange(NodeId node, const AreaProps &props,
                                 AreaState &state, std::int64_t now) {
  // The toolkit moved the caret or changed the text: the area draws them and
  // scrolls the least that shows the caret (file-tracking R45).
  state.editor.Select(props.caret, props.anchor);
  state.editor.Touch(now);
  state.reveal = true;
  if (props.serial != state.serial || props.sets != state.sets) {
    state.serial = props.serial;
    if (state.layout != nullptr) {
      state.layout->SetText(props.text);
    }
  }
  if (props.sets != state.sets) {
    // The app set the text: the area scrolls to the top (R10).
    state.sets = props.sets;
    state.reveal = false;
    if (const auto scroller = scrollers_.find(node);
        scroller != scrollers_.end()) {
      scroller->second.ScrollBy(-std::numeric_limits<double>::max(), now);
    }
  }
}

bool WindowScene::ScrollersAnimating(std::int64_t now) const {
  bool animating = false;
  VisitScrollers(*this, [&animating, now](const Scroller &scroller) {
    animating = animating || scroller.Animating(now);
  });
  return animating;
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
      wanted_.push_back({.window = id_,
                         .node = id,
                         .first = range->first,
                         .last = range->last});
    }
  }
}

void WindowScene::OnCreate(std::int64_t now, const Styling &styling) {
  NoteSizeBoxes();
  motion_.OnCreate(*tree_, now, {.theme = styling.theme, .variant = variant_});
}

void WindowScene::NoteSetTexts(const ChangedWindow &changed) {
  for (const NodeChange &change : changed.nodes) {
    const auto found = field_states_.find(change.node);
    if (!change.text || found == field_states_.end()) {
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
  committed_ = true;
  Apply(interaction_.Retain(
            [&tree](NodeId id) { return StateOf(tree, id); },
            [&](NodeId id) { return ButtonsHeldOn(tree, changed, id); }),
        now);
  NoteEvent(now, false);
  std::erase_if(field_states_, [&tree](const auto &entry) {
    const Node *node = tree.Find(entry.first);
    return node == nullptr || node->kind != protocol::app::NodeKind::kField;
  });
  NoteSetTexts(changed);
  TrackRows();
  TrackScrollers();
  NoteSizeBoxes();
  NoteGrids(now);
  NoteAreas(changed, now);
  motion_.OnCommit(tree, changed, now,
                   {.theme = styling.theme, .variant = variant_}, layout_);
}

void WindowScene::RequestFocus(std::optional<NodeId> node) {
  focus_request_ = node;
  stale_ = true;
}

void WindowScene::MoveFocusWithin(const FocusMove &move) {
  focus_moves_.push_back(move);
  stale_ = true;
}

// controls-state-in-app-part-1 R12: before the frame is resolved, so it shows
// the move. The nodes are the committed tree's, as the frame last shown has
// none the commit added.
void WindowScene::ApplyFocusMoves(std::int64_t now) {
  for (const FocusMove &move : std::exchange(focus_moves_, {})) {
    const std::optional<NodeId> focus = interaction_.Focused();
    if (!focus || !IsBelow(*tree_, *focus, move.within) ||
        StateOf(*tree_, move.node) != NodeState::kEnabled) {
      continue;
    }
    Effects effects = interaction_.MoveTo(move.node, shown_);
    if (!move.reveal) {
      effects.reveal.reset();
    }
    Apply(effects, now);
  }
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
    const auto [across, down] = ScrollersOf(*this, scroll);
    const std::optional<RectF> box = layout_.Box(target);
    if (down == nullptr || !box || !IsBelow(*tree_, target, scroll)) {
      continue;
    }
    down->ScrollBy(box->y - down->Offset(now), now);
    if (across != nullptr) {
      across->ScrollBy(box->x - across->Offset(now), now);
    }
  }
}

std::vector<protocol::app::TextPointer> WindowScene::TakeTextPointers() {
  return std::exchange(text_pointers_, {});
}

std::vector<protocol::app::BoxPointer> WindowScene::TakeBoxPointers() {
  return std::exchange(box_pointers_, {});
}

std::vector<protocol::app::FieldFocus> WindowScene::TakeFieldFocus() {
  std::vector<protocol::app::FieldFocus> told;
  for (const FieldFocus &change : std::exchange(field_focus_, {})) {
    told.push_back(
        {.window = id_, .node = change.node, .focused = change.focused});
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
                                                  double inner,
                                                  std::int64_t now) {
  const Node *node = tree_->Find(id);
  const auto *props =
      node == nullptr ? nullptr : std::get_if<FieldProps>(&node->props);
  if (props == nullptr) {
    return std::nullopt;
  }
  // The focused field has a drawing to show its caret, where its props have it.
  const bool focused = interaction_.Focused() == id;
  if (focused) {
    DrawingOf(id, *props);
  }
  const auto found = field_states_.find(id);
  if (found == field_states_.end()) {
    return std::nullopt;
  }
  FieldState &state = found->second;
  FieldDrawing &drawing = state.drawing;
  // The toolkit moves a field's caret and selection by `set-field-text`: they
  // are the drawing's from the props, whenever the text was set since the last
  // frame or they differ from those the props last had, since two sets between
  // frames can leave the same caret as the last frame took (file-tracking R39,
  // steadier-speed-checks R22).
  const bool text_set = std::exchange(state.set_by_app, false);
  if (text_set || props->caret != state.caret ||
      props->anchor != state.anchor) {
    drawing.Select(props->caret, props->anchor);
    state.caret = props->caret;
    state.anchor = props->anchor;
  }
  drawing.Settle(layout);
  FieldShown shown;
  shown.scroll = drawing.Scroll(layout, inner);
  shown.caret = drawing.Caret();
  shown.selection = drawing.Selection();
  shown.caret_shown = drawing.CaretShown(now, interaction_.KeyboardFocus());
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
  ApplyFocusMoves(now);
  const StatesOf states = [this](NodeId node) {
    return interaction_.States(node);
  };
  const FieldsOf fields = [this, now](NodeId id, const TextLayout &layout,
                                      double inner) {
    return ShownField(id, layout, inner, now);
  };
  caret_drawn_ = false;
  const ScrollsOf scrolls = [this, now](NodeId id) {
    return ShownScroll(id, now);
  };
  const AreasOf areas = [this, now, &styling](NodeId id, double width,
                                              double height) {
    return ShownArea(id, width, height, now, styling);
  };
  const GridsOf grids = [this, now, &styling](NodeId id) {
    return PlaceOfGrid(id, now, styling);
  };
  ResolveFrame(FrameInputs{.tree = tree_,
                           .layout = &layout_,
                           .theme = styling.theme,
                           .variant = variant_,
                           .text = styling.text,
                           .motion = &motion_,
                           .now = now,
                           .states = &states,
                           .fields = &fields,
                           .scrolls = &scrolls,
                           .areas = &areas,
                           .grids = &grids},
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
      state.drawn.Resize(props->rows, props->columns);
      state.view.Resize(props->rows, props->columns, now);
    }
    kept.emplace(id, std::move(state));
  }
  grids_ = std::move(kept);
}

bool WindowScene::IsField(NodeId id) const {
  const Node *node = tree_->Find(id);
  return node != nullptr && node->kind == protocol::app::NodeKind::kField;
}

std::optional<NodeId> WindowScene::CellEditorOf(NodeId grid) const {
  const Node *node = tree_->Find(grid);
  if (node == nullptr) {
    return std::nullopt;
  }
  const auto found = std::ranges::find_if(
      node->children, [&](NodeId child) { return IsField(child); });
  if (found == node->children.end()) {
    return std::nullopt;
  }
  return *found;
}

std::optional<NodeId> WindowScene::LinkedFieldOf(NodeId grid) const {
  const Node *node = tree_->Find(grid);
  const auto *props =
      node == nullptr ? nullptr : std::get_if<GridProps>(&node->props);
  if (props == nullptr || props->linked_field < 0) {
    return std::nullopt;
  }
  return static_cast<NodeId>(props->linked_field);
}

std::vector<protocol::app::GridPointer> WindowScene::TakeGridPointers() {
  return std::exchange(grid_pointers_, {});
}

// A press the app's grid editor takes: on the grid, the cell or header at its
// place in the window, or on the grid's linked field or cell
// editor, which the pointer names by the field's node (file-tracking R39).
void WindowScene::ApplyGridInput(const GridInput &input, std::int64_t now) {
  protocol::app::GridPointer pointer;
  pointer.window = id_;
  pointer.node = input.node;
  // The app's grid input counts the presses, from their times (ADR 0039).
  pointer.count = 1;
  pointer.modifiers = HeldModifiers();
  pointer.time = static_cast<std::uint64_t>(now) / kMicrosPerMilli;
  if (input.kind == GridInput::Kind::kPress) {
    const auto found = grids_.find(input.node);
    const ResolvedNode *node = ShownNode(shown_, input.node);
    if (found == grids_.end() || node == nullptr) {
      return;
    }
    const GridState &state = found->second;
    const scene::GridHit hit = scene::CellAt(
        input.x / shown_.scale - node->box.x,
        input.y / shown_.scale - node->box.y, state.view.ScrollX(now),
        state.view.ScrollY(now), state.rows, state.columns);
    pointer.header = hit.kind != scene::GridHit::Kind::kCell;
    pointer.row = pointer.header ? 0 : hit.cell.row;
    pointer.column = pointer.header ? 0 : hit.cell.column;
  }
  grid_pointers_.push_back(pointer);
}

// One of the app's calls on a grid, as the commit made it (R33, R34).
void WindowScene::ApplyGridCall(NodeId grid, GridState &state,
                                const GridCall &call, std::int64_t now) {
  switch (call.kind) {
    case GridCall::Kind::kSelect:
      state.drawn.Select(call.cell);
      state.view.Reveal(call.cell, now);
      break;
    case GridCall::Kind::kOpen:
      if (LinkedFieldOf(grid) == call.field) {
        state.open = GridField::kLinkedField;
      } else if (CellEditorOf(grid) == call.field) {
        state.open = GridField::kCellEditor;
      }
      break;
    case GridCall::Kind::kEnd:
      state.open.reset();
      break;
    case GridCall::Kind::kPending:
      if (call.present) {
        state.drawn.SetPending(call.text, call.by_typing, call.in_linked_field);
      } else {
        state.drawn.ClearPending();
      }
      break;
    case GridCall::Kind::kCommit:
      state.drawn.SetCommit(call.cell, call.text, call.after_input);
      break;
  }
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
    state.drawn.CellsSet(answer.cells);
  }
  for (const GridCall &call : answer.calls) {
    ApplyGridCall(answer.node, state, call, now);
  }
  stale_ = true;
}

namespace {

// The open cell editor of the grid placed as `place`, whose cell is `cell`,
// with the whole text its field holds, as the field lays it out.
std::optional<OpenCellEditor> OpenCellEditorOf(const Tree &tree,
                                               const GridPlace &place,
                                               scene::CellPos cell) {
  if (place.open != GridField::kCellEditor || !place.cell_editor.has_value()) {
    return std::nullopt;
  }
  const Node *field = tree.Find(*place.cell_editor);
  if (field == nullptr) {
    return std::nullopt;
  }
  const auto *text = std::get_if<FieldProps>(&field->props);
  if (text == nullptr) {
    return std::nullopt;
  }
  return OpenCellEditor{.cell = cell, .text = text->text};
}

}  // namespace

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
  place.cell_editor = CellEditorOf(id);
  place.linked_field = LinkedFieldOf(id);
  place.open = state.open;
  place.shown =
      state.view.Shown(*props->cells, state.drawn, measure, scale, now,
                       OpenCellEditorOf(*tree_, place, state.drawn.Selected()));
  return place;
}

}  // namespace solibre::display
