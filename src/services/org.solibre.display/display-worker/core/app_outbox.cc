#include "app_outbox.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "area_edits.h"
#include "protocol/app.h"
#include "scene/area_editor.h"
#include "scene/kept_messages.h"
#include "scene/limits.h"
#include "scene/text_rope.h"

namespace solibre::display {
namespace {

namespace app = protocol::app;

// Whether the message is one of the kinds.
template <typename... Kinds>
bool HoldsAny(const app::FromWorker &message) {
  return (std::holds_alternative<Kinds>(message) || ...);
}

/// The first retry of a seal, and the longest wait between two, in
/// microseconds (R9).
constexpr std::int64_t kFirstRetry = 100'000;
constexpr std::int64_t kLongestRetry = 1'000'000;

// Whether the message is one of a focused set, which a `focused-app` starts.
bool InFocusedSet(const app::FromWorker &message) {
  return std::holds_alternative<app::FocusedApp>(message) ||
         std::holds_alternative<app::FocusedMenu>(message) ||
         std::holds_alternative<app::FocusedMenusEnd>(message);
}

// The kept message of an app that a message is, if it is one.
std::optional<scene::KeptMessage> KeptOf(const app::FromWorker &message) {
  if (std::holds_alternative<app::Quit>(message)) {
    return scene::KeptMessage{scene::MessageKind::kQuit, 0};
  }
  if (std::holds_alternative<app::Reopen>(message)) {
    return scene::KeptMessage{scene::MessageKind::kReopen, 0};
  }
  if (std::holds_alternative<app::Settings>(message)) {
    return scene::KeptMessage{scene::MessageKind::kSettings, 0};
  }
  if (const auto *picked = std::get_if<app::Picked>(&message)) {
    return scene::KeptMessage{scene::MessageKind::kPicked, picked->item};
  }
  if (const auto *open = std::get_if<app::Open>(&message)) {
    return scene::KeptMessage{scene::MessageKind::kOpen, 0, open->path};
  }
  if (std::holds_alternative<app::About>(message)) {
    return scene::KeptMessage{scene::MessageKind::kAbout, 0};
  }
  if (const auto *asked = std::get_if<app::UndoAsked>(&message)) {
    return scene::KeptMessage{
        scene::MessageKind::kUndoAsked, asked->window, {}, asked->redo};
  }
  if (const auto *caret = std::get_if<app::AreaCaret>(&message)) {
    scene::KeptMessage kept{
        scene::MessageKind::kAreaCaret, 0, {}, false, caret->window};
    kept.caret = {caret->node, caret->line, caret->column, caret->selected,
                  caret->lines};
    return kept;
  }
  if (const auto *answer = std::get_if<app::PopUpAnswer>(&message)) {
    return scene::KeptMessage{scene::MessageKind::kPopUpAnswer,
                              answer->item,
                              {},
                              false,
                              answer->pop_up};
  }
  return std::nullopt;
}

// The message a kept message is.
app::FromWorker MessageOf(const scene::KeptMessage &kept) {
  switch (kept.kind) {
    case scene::MessageKind::kQuit:
      return app::Quit{};
    case scene::MessageKind::kReopen:
      return app::Reopen{};
    case scene::MessageKind::kSettings:
      return app::Settings{};
    case scene::MessageKind::kOpen:
      return app::Open{kept.path};
    case scene::MessageKind::kAbout:
      return app::About{};
    case scene::MessageKind::kUndoAsked:
      return app::UndoAsked{kept.item, kept.redo};
    case scene::MessageKind::kPopUpAnswer:
      return app::PopUpAnswer{kept.window, kept.item};
    case scene::MessageKind::kAreaCaret:
      return app::AreaCaret{kept.window,         kept.caret.node,
                            kept.caret.line,     kept.caret.column,
                            kept.caret.selected, kept.caret.lines};
    case scene::MessageKind::kPicked:
      break;
  }
  return app::Picked{kept.item};
}

// Keeps the message, as its kind says, after those kept.
bool KeepMessage(scene::KeptMessages &messages,
                 const scene::KeptMessage &kept) {
  return kept.kind == scene::MessageKind::kOpen
             ? messages.KeepOpen(kept.path)
             : messages.Keep(kept.kind, kept.item, kept.redo, kept.window);
}

// Whether `kept` is a message of type `Kind` that `message` is too, for the
// same `key`.
template <typename Kind, typename Key>
bool SameKey(const app::FromWorker &kept, const Kind &message, Key key) {
  const auto *other = std::get_if<Kind>(&kept);
  return other != nullptr && key(*other) == key(message);
}

// Whether the kept message is of the message's kind, for the same node of the
// same window.
template <typename Kind>
bool SameNode(const app::FromWorker &kept, const Kind &message) {
  const auto *other = std::get_if<Kind>(&kept);
  return other != nullptr && other->window == message.window &&
         other->node == message.node;
}

// Whether `message` is one of `Kinds` and `kept` is another for the same node.
template <typename... Kinds>
bool SameAnyNode(const app::FromWorker &kept, const app::FromWorker &message) {
  return ((std::holds_alternative<Kinds>(message) &&
           SameNode(kept, std::get<Kinds>(message))) ||
          ...);
}

// Whether `kept` is an answer for the text area of `message`, a set or a
// refusal, of which only the newest is kept.
template <typename Answer>
bool SameArea(const app::FromWorker &kept, const Answer &message) {
  return SameNode(kept, app::AreaSet{message.window, message.node}) ||
         SameNode(kept, app::AreaRefused{message.window, message.node,
                                         app::AreaRefusal::kStale});
}

// Whether `kept` is an answer for the grid of `message`, a set or a refusal.
template <typename Answer>
bool SameGrid(const app::FromWorker &kept, const Answer &message) {
  return SameNode(kept, app::CellsSet{message.window, message.node}) ||
         SameNode(kept, app::CellsRefused{message.window, message.node});
}

// Whether a grid event moves the selection or is a pending text, of which the
// one just before it for the same grid is replaced (R34).
bool Coalesces(const app::GridEvent &event) {
  return event.kind == app::GridEventKind::kSelected ||
         event.kind == app::GridEventKind::kPending;
}

// Whether the message answers a text area's set or a grid's cell sets.
bool IsAnswer(const app::FromWorker &message) {
  return HoldsAny<app::AreaSet, app::AreaRefused, app::CellsSet,
                  app::CellsRefused>(message);
}

// Whether `kept` is the answer `message` replaces: for the same area or grid.
bool SameAnswer(const app::FromWorker &kept, const app::FromWorker &message) {
  return std::visit(
      [&](const auto &answer) {
        if constexpr (requires { answer.node; }) {
          using Answer = std::remove_cvref_t<decltype(answer)>;
          constexpr bool kGrid = std::is_same_v<Answer, app::CellsSet> ||
                                 std::is_same_v<Answer, app::CellsRefused>;
          return kGrid ? SameGrid(kept, answer) : SameArea(kept, answer);
        } else {
          return false;
        }
      },
      message);
}

// The text of a rope.
std::string TextOf(const scene::TextRope &rope) {
  std::string text;
  text.reserve(rope.Size());
  rope.ForEachChunk(0, rope.Size(),
                    [&text](std::string_view piece) { text.append(piece); });
  return text;
}

}  // namespace

std::optional<app::FromWorker> CopyOf(const app::FromWorker &message) {
  return std::visit(
      [](const auto &concrete) -> std::optional<app::FromWorker> {
        if constexpr (std::is_copy_constructible_v<
                          std::remove_cvref_t<decltype(concrete)>>) {
          return app::FromWorker{concrete};
        } else {
          return std::nullopt;
        }
      },
      message);
}

bool AppOutbox::Keeps(const app::FromWorker &message) {
  return HoldsAny<app::Edited, app::Flipped, app::Chosen, app::Divided,
                  app::FieldFocus, app::BoxSized, app::Variant, app::RowsWanted,
                  app::Resized, app::AreaSet, app::AreaRefused, app::FoundApp,
                  app::AppState, app::Dismiss, app::CellsSet, app::CellsRefused,
                  app::GridEvent, app::TextStep>(message) ||
         InFocusedSet(message);
}

bool AppOutbox::Same(const app::FromWorker &kept,
                     const app::FromWorker &message) {
  if (SameAnyNode<app::Edited, app::Flipped, app::Chosen, app::Divided,
                  app::FieldFocus, app::BoxSized, app::RowsWanted>(kept,
                                                                   message)) {
    return true;
  }
  if (IsAnswer(message)) {
    return SameAnswer(kept, message);
  }
  if (const auto *found = std::get_if<app::FoundApp>(&message)) {
    return SameKey(kept, *found, [](const auto &one) { return one.app; });
  }
  if (const auto *state = std::get_if<app::AppState>(&message)) {
    return SameKey(kept, *state, [](const auto &one) { return one.app; });
  }
  if (HoldsAny<app::Dismiss, app::Variant>(message)) {
    return kept.index() == message.index();
  }
  const auto *resized = std::get_if<app::Resized>(&message);
  return resized != nullptr &&
         SameKey(kept, *resized, [](const auto &one) { return one.window; });
}

void AppOutbox::Barrier() {
  for (auto &[key, edits] : areas_) {
    edits.Barrier();
  }
}

// Joins each area's groups that no message separates in the queue: a group
// joins the area's one before it, passing over other areas' groups, whose
// edits don't depend on its own. A message in between keeps them apart.
void AppOutbox::JoinEdits() {
  std::map<AreaKey, std::size_t> groups;
  std::set<AreaKey> open;
  for (auto entry = queue_.begin(); entry != queue_.end();) {
    if (entry->kind != Entry::Kind::kEdits) {
      open.clear();
      ++entry;
      continue;
    }
    std::size_t &count = groups[entry->area];
    if (open.contains(entry->area)) {
      areas_.at(entry->area).Join(count - 1);
      entry = queue_.erase(entry);
      continue;
    }
    open.insert(entry->area);
    ++count;
    ++entry;
  }
}

bool AppOutbox::CoalescesInto(const app::GridEvent &event) const {
  if (queue_.empty() || !Coalesces(event)) {
    return false;
  }
  const Entry &last = queue_.back();
  if (last.kind != Entry::Kind::kMessage || !last.message.has_value()) {
    return false;
  }
  const auto *before = std::get_if<app::GridEvent>(&*last.message);
  return before != nullptr && before->window == event.window &&
         before->node == event.node && before->kind == event.kind;
}

std::size_t AppOutbox::KeptGridEvents() const {
  return static_cast<std::size_t>(
      std::ranges::count_if(queue_, [](const Entry &entry) {
        return entry.kind == Entry::Kind::kMessage &&
               std::holds_alternative<app::GridEvent>(*entry.message);
      }));
}

bool AppOutbox::GridRoom(std::size_t events) const {
  return events <= GridRoomLeft();
}

std::size_t AppOutbox::GridRoomLeft() const {
  return scene::kMaxKeptGridEvents -
         std::min(KeptGridEvents(), scene::kMaxKeptGridEvents);
}

bool AppOutbox::IsTextStep(const Entry &entry) {
  return entry.kind == Entry::Kind::kMessage && entry.message.has_value() &&
         std::holds_alternative<app::TextStep>(*entry.message);
}

// R51: at most 4,096 `text-step` are kept; past that a field's own are
// replaced by one `cleared`, so its stack drops what it can no longer follow.
void AppOutbox::KeepTextStep(const app::TextStep &step) {
  const auto kept =
      static_cast<std::size_t>(std::ranges::count_if(queue_, IsTextStep));
  if (kept < scene::kMaxKeptTextSteps) {
    queue_.push_back({Entry::Kind::kMessage, app::FromWorker{step}, {}});
    Barrier();
    return;
  }
  std::erase_if(queue_, [&](const Entry &older) {
    if (!IsTextStep(older)) {
      return false;
    }
    const auto &other = std::get<app::TextStep>(*older.message);
    return other.window == step.window && other.node == step.node;
  });
  queue_.push_back({Entry::Kind::kMessage,
                    app::FromWorker{app::TextStep{step.window, step.node, 0,
                                                  app::UndoChange::kCleared}},
                    {}});
  Barrier();
}

void AppOutbox::Keep(const app::FromWorker &message) {
  if (const auto *step = std::get_if<app::TextStep>(&message)) {
    KeepTextStep(*step);
    return;
  }
  if (const auto *event = std::get_if<app::GridEvent>(&message);
      event != nullptr && CoalescesInto(*event)) {
    queue_.back().message = CopyOf(message);
    return;
  }
  // A `focused-app` starts a new focused set, which the one kept is not.
  const bool starts_set = std::holds_alternative<app::FocusedApp>(message);
  // A kept `text-step` is a barrier: nothing before it is replaced by what
  // comes after it, so a field's `edited` and its steps stay in order.
  const auto last_step =
      std::ranges::find_if(queue_.rbegin(), queue_.rend(), IsTextStep);
  const auto from =
      last_step == queue_.rend() ? queue_.begin() : last_step.base();
  const auto dropped =
      std::remove_if(from, queue_.end(), [&](const Entry &older) {
        return older.kind == Entry::Kind::kMessage &&
               (starts_set ? InFocusedSet(*older.message)
                           : Same(*older.message, message));
      });
  const bool replaced = dropped != queue_.end();
  queue_.erase(dropped, queue_.end());
  if (replaced) {
    JoinEdits();
  }
  if (auto copy = CopyOf(message)) {
    queue_.push_back({Entry::Kind::kMessage, std::move(copy), {}});
    Barrier();
  }
}

bool AppOutbox::SendEntry(const Entry &entry) {
  if (entry.message.has_value()) {
    return output_->ToApp(*entry.message);
  }
  const scene::KeptMessage *kept = messages_.Front();
  if (kept == nullptr) {
    return true;
  }
  if (!output_->ToApp(MessageOf(*kept))) {
    return false;
  }
  messages_.Pop();
  return true;
}

AppOutbox::Sent AppOutbox::SendEdit(const AreaKey &area, std::uint32_t serial,
                                    const AreaChange &change) {
  app::AreaEditedOut edited;
  edited.window = area.first;
  edited.node = area.second;
  edited.serial = serial;
  edited.start = change.start;
  edited.end = change.end;
  if (change.inserted.Size() <= scene::kMaxAreaEditInlineBytes) {
    edited.text = TextOf(change.inserted);
    return output_->ToApp(edited) ? Sent::kTaken : Sent::kRefused;
  }
  // The memfd lives only as long as this send, taken or not.
  const auto sealed = output_->SealAreaText(change.inserted);
  if (!sealed) {
    return Sent::kSealFailed;
  }
  retry_delay_ = 0;
  edited.text_memfd = app::BorrowedMemfd{sealed->fd.Get(), sealed->bytes};
  return output_->ToApp(edited) ? Sent::kTaken : Sent::kRefused;
}

void AppOutbox::SealFailed() {
  retry_delay_ = retry_delay_ == 0 ? kFirstRetry
                                   : std::min(retry_delay_ * 2, kLongestRetry);
  retry_at_ = output_->Now() + retry_delay_;
}

void AppOutbox::KeepEdit(const AreaKey &area, std::uint32_t serial,
                         const AreaChange &change) {
  if (areas_[area].Add(serial, change)) {
    queue_.push_back({Entry::Kind::kEdits, std::nullopt, area});
  }
}

bool AppOutbox::FlushEdits(const AreaKey &area) {
  const auto found = areas_.find(area);
  if (found == areas_.end()) {
    return true;
  }
  AreaEdits &edits = found->second;
  while (const KeptEdit *edit = edits.Front()) {
    const Sent sent = SendEdit(area, edit->serial, edit->change);
    if (sent == Sent::kSealFailed) {
      SealFailed();
    }
    if (sent != Sent::kTaken) {
      return false;
    }
    if (edits.Pop()) {
      break;
    }
  }
  if (edits.Empty()) {
    areas_.erase(found);
  }
  return true;
}

bool AppOutbox::Flush() {
  while (!queue_.empty()) {
    const Entry &front = queue_.front();
    const bool went = front.kind == Entry::Kind::kEdits ? FlushEdits(front.area)
                                                        : SendEntry(front);
    if (!went) {
      return false;
    }
    queue_.pop_front();
  }
  return true;
}

// A caret replaces the one kept for its area, or the oldest at the cap, which
// frees their places in the queue; one is always kept, so the queue gains the
// one place.
bool AppOutbox::KeepKept(const scene::KeptMessage &kept) {
  if (kept.kind != scene::MessageKind::kAreaCaret) {
    return KeepMessage(messages_, kept);
  }
  FreePlaces(messages_.KeepAreaCaret(kept.window, kept.caret));
  return true;
}

void AppOutbox::Send(const app::FromWorker &message) {
  if (closed_) {
    return;
  }
  gave_ = true;
  // A message never goes ahead of one kept before it.
  if (!ping_.has_value() && queue_.empty() && output_->ToApp(message)) {
    return;
  }
  if (const auto kept = KeptOf(message)) {
    if (KeepKept(*kept)) {
      queue_.push_back({Entry::Kind::kKept, std::nullopt, {}});
      Barrier();
    }
  } else if (Keeps(message)) {
    Keep(message);
  }
}

void AppOutbox::FreePlaces(const std::vector<std::size_t> &places) {
  if (places.empty()) {
    return;
  }
  // The queue holds one `kKept` entry for each message kept, in order: the
  // places name them by their number among those.
  std::size_t kept = 0;
  std::size_t next = 0;
  std::erase_if(queue_, [&](const Entry &entry) {
    if (entry.kind != Entry::Kind::kKept) {
      return false;
    }
    const bool freed = next < places.size() && places.at(next) == kept;
    next += freed ? 1 : 0;
    ++kept;
    return freed;
  });
  JoinEdits();
}

void AppOutbox::DropCarets(std::uint32_t window) {
  FreePlaces(messages_.DropCarets(window));
}

void AppOutbox::DropCaret(std::uint32_t window, std::uint32_t node) {
  FreePlaces(messages_.DropCaret(window, node));
}

void AppOutbox::SendAreaEdit(std::uint32_t window, std::uint32_t node,
                             std::uint32_t serial, const AreaChange &change) {
  if (closed_) {
    return;
  }
  gave_ = true;
  const AreaKey area{window, node};
  if (!ping_.has_value() && queue_.empty()) {
    const Sent sent = SendEdit(area, serial, change);
    if (sent == Sent::kTaken) {
      return;
    }
    if (sent == Sent::kSealFailed) {
      SealFailed();
    }
  }
  KeepEdit(area, serial, change);
}

std::optional<std::uint32_t> AppOutbox::SendPing(std::uint32_t serial) {
  if (closed_) {
    return std::nullopt;
  }
  if (queue_.empty() && !ping_.has_value() &&
      output_->ToApp(app::Ping{serial})) {
    return serial;
  }
  ping_ = serial;
  return std::nullopt;
}

std::optional<std::uint32_t> AppOutbox::OnWritable() {
  std::optional<std::uint32_t> taken;
  if (ping_) {
    if (!output_->ToApp(app::Ping{*ping_})) {
      return std::nullopt;
    }
    taken = ping_;
    ping_.reset();
  }
  // A failed seal is tried again at its deadline, whatever the room.
  if (!retry_at_) {
    static_cast<void>(Flush());
  }
  return taken;
}

void AppOutbox::OnTime() {
  if (closed_ || !retry_at_ || output_->Now() < *retry_at_) {
    return;
  }
  retry_at_.reset();
  static_cast<void>(Flush());
}

bool AppOutbox::TakeGave() { return std::exchange(gave_, false); }

void AppOutbox::Close() {
  closed_ = true;
  queue_.clear();
  areas_.clear();
  static_cast<void>(messages_.Take());
  ping_.reset();
  retry_at_.reset();
}

}  // namespace solibre::display
