#include "node_state.h"

// jscpd:ignore-start (a source names the headers it uses, as its header does)
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <solibre/memory/memory.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>

#include "area_copy.h"
#include "area_out.h"
#include "events.h"
#include "grid_copy.h"
#include "grid_input.h"
#include "grid_session.h"
#include "ports.h"
#include "protocol/app.h"
// jscpd:ignore-end
#include "grid_editor.h"
#include "scene/grid_geometry.h"
#include "scene/grid_keys.h"
#include "scene/rules.h"
#include "scene/values.h"
#include "window_model.h"

namespace solibre::toolkit::detail {
namespace {

namespace app = display::protocol::app;
namespace scene = display::scene;
using Result = std::expected<void, Error>;

// The pre-order of a node's subtree, over either constness.
template <typename Node>
std::vector<Node *> PreOrder(Node &root) {
  std::vector<Node *> order;
  std::vector<Node *> pending{&root};
  while (!pending.empty()) {
    Node *node = pending.back();
    pending.pop_back();
    order.push_back(node);
    const auto &children = node->Children();
    for (auto child = children.rbegin(); child != children.rend(); ++child) {
      pending.push_back(*child);
    }
  }
  return order;
}

// A field's text, which holds at most its maximum length of code points and
// 1,024 bytes, and its placeholder, which holds at most 256 bytes.
Result CheckFieldRecord(const Properties &next) {
  if (next.text.size() > app::kSetFieldText.max) {
    return std::unexpected(Error::kFieldTextTooLong);
  }
  if (next.placeholder.size() > app::kSetFieldPlaceholder.max) {
    return std::unexpected(Error::kTextTooLong);
  }
  return Mapped(scene::CheckFieldText(next.text, next.max_length));
}

}  // namespace

namespace {

// The rules every kind's item holds to: its bounds, role, label and tooltip.
Result CheckItemOf(const Properties &record) {
  const app::Item &item = record.item;
  const scene::ItemBounds bounds{.min_width = item.min_width,
                                 .max_width = item.max_width,
                                 .min_height = item.min_height,
                                 .max_height = item.max_height};
  if (const auto fits = Mapped(scene::CheckItem(bounds)); !fits) {
    return fits;
  }
  if (const auto role = Mapped(scene::CheckRole(item.role)); !role) {
    return role;
  }
  if (item.label.size() > app::kItemLabel.max) {
    return std::unexpected(Error::kTextTooLong);
  }
  return Mapped(scene::CheckTooltip(record.tooltip));
}

}  // namespace

namespace {

// What a record must hold for its kind, beyond the item every kind has.
Result CheckKindRecord(scene::Kind kind, const Properties &record) {
  switch (kind) {
    case scene::Kind::kText:
      return Mapped(scene::CheckText(record.text));
    case scene::Kind::kField:
      return CheckFieldRecord(record);
    case scene::Kind::kChoice:
      return Mapped(scene::CheckChoice(
          static_cast<scene::ChoiceShape>(record.choice_shape),
          static_cast<scene::ChoiceState>(record.choice_state)));
    default:  // The other kinds have nothing more.
      break;
  }
  return {};
}

}  // namespace

Result CheckRecord(scene::Kind kind, const Properties &record) {
  if (const auto item = CheckItemOf(record); !item) {
    return item;
  }
  return CheckKindRecord(kind, record);
}

namespace {

app::Property PropertyOf(const MotionMessage &message) {
  return std::visit([](const auto &one) { return one.property; }, message);
}

// Whether a transition of duration 0, which takes the transition away.
bool IsZeroTransition(const app::SetTransition &transition) {
  const auto duration = scene::ParseDuration(transition.duration);
  return duration && !duration->IsName() && duration->number == 0;
}

// The motions as they stand once the app's request is made: a transition or
// an animation of a property replaces the one it had, a transition of
// duration 0 and a stop take theirs away.
void ApplyMotion(std::vector<MotionMessage> &motions,
                 const MotionMessage &message) {
  const bool transition = std::holds_alternative<app::SetTransition>(message);
  std::erase_if(motions, [&](const MotionMessage &one) {
    return std::holds_alternative<app::SetTransition>(one) == transition &&
           PropertyOf(one) == PropertyOf(message);
  });
  const auto *set = std::get_if<app::SetTransition>(&message);
  const bool removes = std::holds_alternative<app::StopAnimation>(message) ||
                       (set != nullptr && IsZeroTransition(*set));
  if (!removes) {
    motions.push_back(message);
  }
}

}  // namespace

std::size_t TextBytesOf(scene::Kind kind, const Properties &properties) {
  if (kind == scene::Kind::kText) {
    return properties.text.size();
  }
  if (kind == scene::Kind::kField) {
    return properties.text.size() + properties.placeholder.size();
  }
  return 0;
}

NodeState::NodeState(scene::Kind kind, Properties properties,
                     NodeEvents *events)
    : events_(events),
      area_(kind == scene::Kind::kTextArea ? std::make_unique<AreaCopy>()
                                           : nullptr),
      grid_(kind == scene::Kind::kGrid ? std::make_unique<GridCopy>()
                                       : nullptr),
      session_(kind == scene::Kind::kGrid
                   ? std::make_unique<GridSession>(properties.rows,
                                                   properties.columns)
                   : nullptr),
      props_(std::move(properties)),
      kind_(kind) {
  model_ = {.text = props_.text,
            .caret = props_.text.size(),
            .anchor = props_.text.size()};
}

void NodeState::UseGridMemory(memory::MemoryPort &memory) {
  if (grid_ != nullptr) {
    grid_ = std::make_unique<GridCopy>(memory);
  }
}

Result NodeState::SetLabelFor(NodeState *control) {
  if (control == label_for_) {
    return {};
  }
  if (control != nullptr &&
      (control == this || control->kind_ == scene::Kind::kText)) {
    return std::unexpected(Error::kOutOfRange);
  }
  NodeState *old = std::exchange(label_for_, control);
  if (old != nullptr) {
    std::erase(old->labels_, this);
  }
  if (control != nullptr) {
    control->labels_.push_back(this);
  }
  for (NodeState *end : {old, control, this}) {
    if (end != nullptr && end->window_ != nullptr) {
      end->window_->RecordChanged(*end);
    }
  }
  return {};
}

NodeState::~NodeState() {
  if (label_for_ != nullptr) {
    std::erase(label_for_->labels_, this);
    if (label_for_->window_ != nullptr) {
      label_for_->window_->RecordChanged(*label_for_);
    }
  }
  for (NodeState *label : labels_) {
    label->label_for_ = nullptr;
    if (label->window_ != nullptr) {
      label->window_->RecordChanged(*label);
    }
  }
  if (linked_ != nullptr) {
    linked_->linked_of_ = nullptr;
  }
  if (linked_of_ != nullptr) {
    // The grid's record no longer names a field that is gone.
    linked_of_->linked_ = nullptr;
    if (linked_of_->window_ != nullptr) {
      linked_of_->window_->RecordChanged(*linked_of_);
    }
  }
  if (parent_ != nullptr) {
    parent_->Release(*this);
  }
  for (NodeState *child : children_) {
    child->parent_ = nullptr;
  }
}

std::vector<NodeState *> NodeState::Subtree() { return PreOrder(*this); }

std::vector<const NodeState *> NodeState::Subtree() const {
  return PreOrder(*this);
}

Result NodeState::CheckPlacement(const NodeState &child,
                                 const Placement &placement,
                                 std::size_t leaving) const {
  if (const auto holds = Mapped(
          scene::CheckChild(kind_, child.kind_, children_.size() - leaving));
      !holds) {
    return holds;
  }
  const bool before_is_child =
      placement.before != nullptr &&
      std::ranges::find(children_, placement.before) != children_.end();
  if (const auto before = Mapped(scene::CheckBefore(
          placement.before != nullptr ? 1 : 0, kind_, before_is_child));
      !before) {
    return before;
  }
  if (kind_ != scene::Kind::kList) {
    return {};
  }
  const bool held = std::ranges::any_of(
      children_,
      [&](const NodeState *sibling) { return sibling->row_ == placement.row; });
  return Mapped(scene::CheckRow(placement.row, props_.rows, held));
}

Result NodeState::CheckReplacement(const NodeState *old_child,
                                   const NodeState &next) const {
  const std::size_t leaving = old_child != nullptr ? 1 : 0;
  if (const auto placed = CheckPlacement(next, Placement{}, leaving); !placed) {
    return placed;
  }
  return window_ == nullptr ? Result{}
                            : window_->CheckJoin(*this, next, old_child);
}

Result NodeState::Adopt(NodeState &child, Placement placement) {
  if (const auto placed = CheckPlacement(child, placement); !placed) {
    return placed;
  }
  if (window_ != nullptr) {
    if (const auto fits = window_->CheckJoin(*this, child); !fits) {
      return fits;
    }
  }
  child.parent_ = this;
  child.row_ = kind_ == scene::Kind::kList ? placement.row : 0;
  children_.insert(placement.before != nullptr
                       ? std::ranges::find(children_, placement.before)
                       : children_.end(),
                   &child);
  if (window_ != nullptr) {
    window_->Join(child);
  }
  return {};
}

void NodeState::Release(NodeState &child) {
  if (child.parent_ != this) {
    return;
  }
  if (child.window_ != nullptr) {
    child.window_->Leave(child);
  }
  std::erase(children_, &child);
  child.parent_ = nullptr;
  child.row_ = 0;
}

Result NodeState::CheckRoom(std::size_t more) const {
  return window_ == nullptr ? Result{} : window_->CheckRoom(more);
}

Result NodeState::Replace(Properties next) {
  if (const auto fits = CheckRecord(kind_, next); !fits) {
    return fits;
  }
  if (kind_ == scene::Kind::kList) {
    std::optional<std::uint32_t> highest;
    for (const NodeState *child : children_) {
      highest = std::max(highest.value_or(0), child->row_);
    }
    if (const auto above = Mapped(scene::CheckRowsAgainst(next.rows, highest));
        !above) {
      return above;
    }
  }
  const std::size_t text_bytes = TextBytesOf(kind_, next);
  if (window_ != nullptr) {
    if (const auto room = window_->CheckChange(*this, text_bytes); !room) {
      return room;
    }
  }
  Assign(std::move(next));
  if (window_ != nullptr) {
    window_->Recount(*this, text_bytes);
    window_->RecordChanged(*this);
    // A linked label's text names its control (toolkit-polish R18).
    if (label_for_ != nullptr && label_for_->window_ == window_) {
      window_->RecordChanged(*label_for_);
    }
  }
  return {};
}

void NodeState::Assign(Properties next) {
  // The app's set of a field's text puts the caret at its end.
  const bool field_text_set =
      kind_ == scene::Kind::kField && next.text != props_.text;
  props_ = std::move(next);
  if (!field_text_set) {
    return;
  }
  model_ = {.text = props_.text,
            .caret = props_.text.size(),
            .anchor = props_.text.size()};
  if (window_ != nullptr) {
    window_->FieldTextQueued(*this);
  }
}

Result NodeState::AddMotion(MotionMessage message) {
  std::vector<MotionMessage> next = motions_;
  ApplyMotion(next, message);
  if (window_ != nullptr) {
    if (const auto room = window_->CheckMotion(*this, next.size()); !room) {
      return room;
    }
  }
  const std::size_t before = motions_.size();
  motions_ = std::move(next);
  if (window_ != nullptr) {
    const bool queued = announced_;
    if (queued) {
      motions_out_.push_back(std::move(message));
    }
    window_->MotionChanged(*this, before, queued);
  }
  return {};
}

void NodeState::RequestFocus() {
  if (window_ == nullptr) {
    return;
  }
  if (kind_ == Kind::kField || kind_ == Kind::kButton) {
    window_->RequestFocus(*this);
  } else if (props_.focus_stop != nullptr) {
    // A box whose one Tab stop is a control asks for the focus on that stop.
    window_->RequestFocus(*props_.focus_stop);
  }
}

std::expected<void, Error> NodeState::ScrollTo(std::uint32_t row) {
  if (row >= props_.rows) {
    return std::unexpected(Error::kOutOfRange);
  }
  if (window_ == nullptr) {
    return {};
  }
  return window_->RequestScroll(*this, row);
}

std::expected<void, Error> NodeState::ScrollToNode(const NodeState &target) {
  const auto is_this = [this](const NodeState &node) { return &node == this; };
  bool inside = false;
  for (const NodeState *up = target.Parent(); up != nullptr;
       up = up->Parent()) {
    inside = inside || is_this(*up);
  }
  if (!inside) {
    return std::unexpected(Error::kOutOfRange);
  }
  if (window_ == nullptr) {
    return {};
  }
  return window_->RequestScrollTo(*this, target);
}

bool NodeState::SetFocused(bool focused) {
  return std::exchange(focused_, focused) != focused;
}

bool NodeState::FollowModel() {
  if (kind_ != scene::Kind::kField) {
    return false;
  }
  const bool changed = props_.text != model_.text;
  props_.text = model_.text;
  if (window_ != nullptr) {
    window_->Recount(*this, TextBytesOf(kind_, props_));
    window_->FieldTextQueued(*this);
  }
  return changed;
}

void NodeState::Flip(bool on, std::uint32_t serial) {
  props_.on = on;
  props_.seen = serial;
}

void NodeState::Divide(std::int32_t width, std::uint32_t serial) {
  props_.divider_width = width;
  props_.seen = serial;
}

void NodeState::Choose(display::protocol::app::ChoiceState state,
                       std::uint32_t serial) {
  props_.choice_state = state;
  props_.seen = serial;
}

void NodeState::AreaSetQueued() {
  if (window_ != nullptr) {
    window_->AreaQueued(*this);
  }
}

void NodeState::QueueAreaOut(AreaOut message) {
  // A window the worker has not heard of the node in is told the copy whole.
  if (window_ == nullptr || !announced_) {
    return;
  }
  if (!message.change && !area_out_.empty() && !area_out_.back().change) {
    area_out_.back() = std::move(message);
    return;
  }
  area_out_.push_back(std::move(message));
  window_->AreaOutQueued(*this);
}

void NodeState::GridQueued() {
  if (window_ != nullptr && !grid_queued_) {
    grid_queued_ = true;
    window_->AreaQueued(*this);
  }
}

void NodeState::QueueGridCall(Message call) {
  grid_calls_.push_back(std::move(call));
  if (window_ != nullptr) {
    grid_queued_ = true;
    window_->AreaQueued(*this);
  }
}

void NodeState::SelectGridCell(Cell cell) {
  session_->Heard().selected = cell;
  TakeGridEffects(session_->Input().Editor().Select(
      {.row = cell.row, .column = cell.column}, session_->Heard().serial));
}

void NodeState::AnnounceGridEdit(Cell cell, const NodeState &target,
                                 const display::GridEffects &effects) {
  QueueGridCall(display::protocol::app::OpenEdit{.window = 0,
                                                 .node = 0,
                                                 .row = cell.row,
                                                 .column = cell.column,
                                                 .field = target.Id(),
                                                 .text = {}});
  session_->EditOpened();
  TakeGridEffects(effects);
}

// jscpd:ignore-start (the form that takes a field goes with Spreadsheet's)
std::expected<void, Error> NodeState::OpenGridEdit(Cell cell, NodeState &field,
                                                   std::string_view text) {
  const display::GridField asked = &field == linked_
                                       ? display::GridField::kLinkedField
                                       : display::GridField::kCellEditor;
  auto opened = session_->Input().Editor().OpenEdit(
      {.row = cell.row, .column = cell.column}, asked, text,
      session_->Heard().serial);
  if (!opened) {
    return {};
  }
  // An edit pressed in the linked field during pending opens there.
  NodeState &target =
      opened->field == display::GridField::kLinkedField && linked_ != nullptr
          ? *linked_
          : field;
  if (&target != linked_) {
    session_->SetEditField(target.Id());
  }
  AnnounceGridEdit(cell, target, opened->effects);
  return target.Edit(
      [&](Properties &record) { record.text = std::move(opened->text); });
}
// jscpd:ignore-end

std::expected<void, Error> NodeState::OpenGridEdit(Cell cell, EditPlace place,
                                                   std::string_view text) {
  const display::GridField asked = place == EditPlace::kLinkedField
                                       ? display::GridField::kLinkedField
                                       : display::GridField::kCellEditor;
  auto opened = session_->Input().Editor().OpenEdit(
      {.row = cell.row, .column = cell.column}, asked, text,
      session_->Heard().serial);
  if (!opened) {
    return {};
  }
  // An edit pressed in the linked field during pending opens there.
  const bool in_linked = opened->field == display::GridField::kLinkedField;
  NodeState *target = in_linked ? linked_ : CellEditor();
  NodeState *other = in_linked ? CellEditor() : linked_;
  if (target == nullptr) {
    return {};
  }
  session_->ClearEditField();
  AnnounceGridEdit(cell, *target, opened->effects);
  const std::string shown = opened->text;
  const auto set = target->Edit(
      [&](Properties &record) { record.text = std::move(opened->text); });
  if (other != nullptr) {
    // A field that can't hold the text stays as it was (R8).
    [[maybe_unused]] const auto mirrored =
        other->Edit([&](Properties &record) { record.text = shown; });
  }
  return set;
}

void NodeState::EndGridEdit() {
  if (!session_->Input().Editor().OpenField().has_value()) {
    return;
  }
  // `TakeGridEffects` tells the worker the edit has ended.
  TakeGridEffects(session_->Input().Editor().EndEdit(OpenFieldText()));
}

NodeState *NodeState::OpenField() const {
  const std::optional<display::GridField> open =
      session_->Input().Editor().OpenField();
  if (!open) {
    return nullptr;
  }
  if (*open == display::GridField::kLinkedField) {
    return linked_;
  }
  return CellEditorField();
}

bool NodeState::TypeIntoOpenField(std::string_view text,
                                  const NodeFinder &find) const {
  NodeState *field = OpenField();
  if (field == nullptr || field->Model() == nullptr) {
    return false;
  }
  FieldModel &model = *field->Model();
  const std::size_t at = std::min(model.caret, model.text.size());
  model.text.insert(at, text);
  model.caret = model.anchor = at + text.size();
  field->UserEdited(find);
  return true;
}

std::string NodeState::OpenFieldText() const {
  const NodeState *field = OpenField();
  return field == nullptr || field->Model() == nullptr ? std::string()
                                                       : field->Model()->text;
}

NodeState *NodeState::CellEditor() const {
  return kind_ == scene::Kind::kGrid && !children_.empty() ? children_.front()
                                                           : nullptr;
}

NodeState *NodeState::CellEditorField() const {
  // The edit field an app opened with the old `OpenEdit` stands in for the
  // cell editor until that form goes.
  const auto outside = session_->EditField();
  if (outside.has_value()) {
    return window_ != nullptr ? window_->Find(*outside) : nullptr;
  }
  return CellEditor();
}

bool NodeState::OwnsField(const NodeState &field) const {
  return session_ != nullptr && (&field == linked_ || &field == CellEditor() ||
                                 session_->EditField() == field.id_);
}

void NodeState::InputCellSet(Cell cell) {
  const display::scene::CellPos set{.row = cell.row, .column = cell.column};
  session_->Input().Editor().CellsSet(std::span(&set, 1));
  // A commit text queued for the cell would draw over the app's text.
  std::erase_if(grid_calls_, [&](const Message &call) {
    const auto *commit =
        std::get_if<display::protocol::app::GridDrawCommit>(&call);
    return commit != nullptr && commit->row == cell.row &&
           commit->column == cell.column;
  });
}

void NodeState::InputResize(std::uint32_t rows, std::uint32_t columns) {
  session_->Input().Editor().Resize(rows, columns);
  std::erase_if(grid_calls_, [](const Message &call) {
    return std::holds_alternative<display::protocol::app::GridDrawCommit>(call);
  });
}

void NodeState::TakeGridEffects(const display::GridEffects &effects) {
  for (Message &call : session_->Told(effects)) {
    QueueGridCall(std::move(call));
  }
  const NodeState *focus = FocusOfGrid(effects.focus);
  if (focus != nullptr && window_ != nullptr) {
    window_->RequestFocus(*focus);
  }
  HearGrid(effects);
}

NodeState *NodeState::FocusOfGrid(display::GridFocus focus) {
  switch (focus) {
    case display::GridFocus::kNone:
      return nullptr;
    case display::GridFocus::kGrid:
      return this;
    case display::GridFocus::kCellEditor:
      return CellEditorField();
    case display::GridFocus::kLinkedField:
      return linked_;
  }
  return nullptr;
}

void NodeState::HearGrid(const display::GridEffects &effects) {
  session_->Hear(effects, props_.rows, props_.columns,
                 [this](const display::GridEvent &event) {
                   if (events_ != nullptr) {
                     events_->GridEvent(event);
                   }
                 });
}

void NodeState::SetLinkedField(NodeState *linked) {
  if (linked_ != nullptr) {
    linked_->linked_of_ = nullptr;
  }
  if (linked != nullptr && linked->linked_of_ != nullptr) {
    linked->linked_of_->linked_ = nullptr;
  }
  linked_ = linked;
  if (linked != nullptr) {
    linked->linked_of_ = this;
  }
  if (window_ != nullptr) {
    window_->RecordChanged(*this);
  }
}

bool NodeState::AnswerArea(std::optional<AreaRefusal> refusal,
                           std::uint32_t serial) {
  if (!area_ || !area_->Answered(refusal, serial)) {
    return false;
  }
  if (area_->HasUnsent()) {
    AreaSetQueued();
  } else if (!refusal) {
    // The worker put its caret at the end of the text it took; this says
    // where the copy's caret is, which the keys that follow move from.
    AreaOut moved;
    moved.caret = area_->Caret();
    moved.anchor = area_->Anchor();
    QueueAreaOut(std::move(moved));
  }
  return true;
}

void NodeState::UserEdited(const NodeFinder &find) {
  if (!FollowModel()) {
    return;
  }
  const std::uint32_t id = id_;
  if (events_ != nullptr) {
    const std::string text = props_.text;
    const auto amended = events_->Edited(text);
    // An amendment that breaks a rule is dropped: the edit stands.
    if (amended.has_value()) {
      if (NodeState *still = find(id)) {
        [[maybe_unused]] const bool applied = still->Amend(*amended);
      }
    }
  }
  const NodeState *still = find(id);
  if (still == nullptr) {
    return;
  }
  NodeState *grid = still->linked_of_;
  if (grid == nullptr && still->parent_ != nullptr &&
      still->parent_->kind_ == scene::Kind::kGrid) {
    grid = still->parent_;
  }
  if (grid != nullptr) {
    grid->MirrorGridEdit(*still);
  }
}

void NodeState::MirrorGridEdit(const NodeState &field) {
  // An edit opened with the old `OpenEdit` is kept in step by the app.
  if (!session_->Input().Editor().OpenField().has_value() ||
      session_->EditField().has_value()) {
    return;
  }
  NodeState *other = &field == linked_ ? CellEditor() : linked_;
  if (other == nullptr) {
    return;
  }
  const std::string text = field.props_.text;
  // A field that can't hold the text stays as it was (R8).
  [[maybe_unused]] const auto mirrored =
      other->Edit([&](Properties &record) { record.text = text; });
}

bool NodeState::Amend(const std::string &text) {
  if (text == props_.text) {
    return true;
  }
  Properties next = props_;
  next.text = text;
  return Replace(std::move(next)).has_value();
}

}  // namespace solibre::toolkit::detail
