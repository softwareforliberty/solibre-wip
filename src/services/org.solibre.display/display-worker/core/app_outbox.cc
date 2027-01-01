#include "app_outbox.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <iterator>
#include <optional>
#include <ranges>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "protocol/app.h"
#include "scene/kept_messages.h"

namespace solibre::display {
namespace {

namespace app = protocol::app;

// Whether the message is one of the kinds.
template <typename... Kinds>
bool HoldsAny(const app::FromWorker &message) {
  return (std::holds_alternative<Kinds>(message) || ...);
}

// Whether the message is one of a focused set, which a `focused-app` starts.
bool InFocusedSet(const app::FromWorker &message) {
  return std::holds_alternative<app::FocusedApp>(message) ||
         std::holds_alternative<app::FocusedMenu>(message) ||
         std::holds_alternative<app::FocusedMenuItems>(message) ||
         std::holds_alternative<app::FocusedMenuItemsEnd>(message) ||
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
  if (const auto *answer = std::get_if<app::PopUpAnswer>(&message)) {
    return scene::KeptMessage{scene::MessageKind::kPopUpAnswer, answer->item,
                              std::string{}, answer->pop_up};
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
    case scene::MessageKind::kPopUpAnswer:
      return app::PopUpAnswer{.pop_up = kept.window, .item = kept.item};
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
             : messages.Keep(kept.kind, kept.item, kept.window);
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

// The most input to a field, area or grid kept for an app, in order (R46).
constexpr std::size_t kMaxKeptInput = 1024;

// The most `every` drags of boxes kept for an app.
constexpr std::size_t kMaxKeptDrags = 1024;

// The most messages of one focused menu set kept for an app (R42): 1,024
// batches of 32 entries, far more than any menu holds.
constexpr std::size_t kMaxKeptFocused = 1024;

// The most settle pings kept for an app (steadier-speed-checks R19): the
// core has few settles outstanding at once.
constexpr std::size_t kMaxKeptSettlePings = 16;

// Whether the message is input to a field, area, grid, box or flip control,
// which is kept in order and counted. A `region` is queued only when it is a
// flip control's click.
bool IsInput(const app::FromWorker &message) {
  return HoldsAny<app::Key, app::TextPointer, app::TextFocus, app::GridPointer,
                  app::BoxPointer, app::Region>(message);
}

// The message, if it is a `text-pointer` or `box-pointer` drag.
template <typename Pointer>
const Pointer *DragOf(const app::FromWorker &message) {
  const auto *pointer = std::get_if<Pointer>(&message);
  return pointer != nullptr &&
                 pointer->kind ==
                     std::remove_cvref_t<decltype(pointer->kind)>::kDrag
             ? pointer
             : nullptr;
}

// Whether both are a `Pointer`'s drags of the same node.
template <typename Pointer>
bool SameDrag(const app::FromWorker &kept, const app::FromWorker &message) {
  const auto *older = DragOf<Pointer>(kept);
  const auto *newer = DragOf<Pointer>(message);
  return older != nullptr && newer != nullptr &&
         older->window == newer->window && older->node == newer->node;
}

// Whether `message` is a drag that replaces the drag `kept`.
bool ReplacesDrag(const app::FromWorker &kept, const app::FromWorker &message) {
  return SameDrag<app::TextPointer>(kept, message) ||
         SameDrag<app::BoxPointer>(kept, message);
}

// The `box-pointer` a queue's place holds, if it holds one.
const app::BoxPointer *BoxPointerOf(
    const std::optional<app::FromWorker> &message) {
  return message.has_value() ? std::get_if<app::BoxPointer>(&*message)
                             : nullptr;
}

// Whether the message ends a box's press, which is then always kept.
bool EndsBoxPress(const app::BoxPointer &pointer) {
  return pointer.kind == app::BoxPointerKind::kRelease ||
         pointer.kind == app::BoxPointerKind::kCancel;
}

// Whether `kept` is an answer for the grid of `message`, a set or a refusal.
template <typename Answer>
bool SameGrid(const app::FromWorker &kept, const Answer &message) {
  return SameNode(kept, app::CellsSet{message.window, message.node}) ||
         SameNode(kept, app::CellsRefused{message.window, message.node});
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
          return kGrid ? SameGrid(kept, answer) : SameNode(kept, answer);
        } else {
          return false;
        }
      },
      message);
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
  return HoldsAny<app::Flipped, app::Chosen, app::Divided, app::FieldFocus,
                  app::BoxSized, app::Variant, app::RowsWanted, app::Resized,
                  app::AreaSet, app::AreaRefused, app::FoundApp, app::AppState,
                  app::Dismiss, app::CellsSet, app::CellsRefused,
                  app::TextViewport>(message) ||
         IsInput(message) || InFocusedSet(message);
}

bool AppOutbox::Same(const app::FromWorker &kept,
                     const app::FromWorker &message) {
  if (SameAnyNode<app::Flipped, app::Chosen, app::Divided, app::FieldFocus,
                  app::BoxSized, app::RowsWanted, app::TextViewport>(kept,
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

bool AppOutbox::ReplaceLastDrag(const app::FromWorker &message) {
  if (queue_.empty() || queue_.back().kind != Entry::Kind::kMessage) {
    return false;
  }
  std::optional<app::FromWorker> &last = queue_.back().message;
  if (!last.has_value() || !ReplacesDrag(*last, message)) {
    return false;
  }
  last = CopyOf(message);
  return true;
}

void AppOutbox::KeepInput(const app::FromWorker &message) {
  // A drag replaces the drag kept last for the same node, in its place.
  if (ReplaceLastDrag(message)) {
    return;
  }
  const auto kept = std::ranges::count_if(queue_, [](const Entry &entry) {
    return entry.kind == Entry::Kind::kMessage && IsInput(*entry.message);
  });
  const auto *box = std::get_if<app::BoxPointer>(&message);
  if (std::cmp_less(kept, kMaxKeptInput) ||
      (box != nullptr && EndsBoxPress(*box))) {
    queue_.push_back(
        {.kind = Entry::Kind::kMessage, .message = CopyOf(message)});
  } else if (box != nullptr && box->kind == app::BoxPointerKind::kPress) {
    lost_presses_.insert(box->window);
  }
}

bool AppOutbox::Admit(const app::FromWorker &message) {
  // R42: the rules of a focused set hold however its messages go.
  if (InFocusedSet(message) && !AdmitFocused(message)) {
    return false;
  }
  // R3: what follows a dropped press is dropped with it.
  const auto *box = std::get_if<app::BoxPointer>(&message);
  return box == nullptr || AdmitBoxPointer(*box);
}

bool AppOutbox::AdmitBoxPointer(const app::BoxPointer &pointer) {
  if (pointer.kind == app::BoxPointerKind::kPress) {
    lost_presses_.erase(pointer.window);
    return true;
  }
  if (!lost_presses_.contains(pointer.window)) {
    return true;
  }
  if (EndsBoxPress(pointer)) {
    lost_presses_.erase(pointer.window);
  }
  return false;
}

void AppOutbox::KeepEveryDrag(const app::FromWorker &message,
                              std::uint32_t window) {
  const auto kept =
      std::ranges::count(queue_, Entry::Kind::kEveryDrag, &Entry::kind);
  if (std::cmp_greater_equal(kept, kMaxKeptDrags)) {
    // R10: the newest kept of this press makes way, at the queue's end so
    // that nothing goes ahead of what came before it.
    auto backwards = std::views::reverse(queue_);
    const auto newest =
        std::ranges::find_if(backwards, [window](const Entry &entry) {
          const app::BoxPointer *box = BoxPointerOf(entry.message);
          return box != nullptr && box->window == window;
        });
    if (newest == backwards.end() || newest->kind != Entry::Kind::kEveryDrag) {
      return;
    }
    queue_.erase(std::prev(newest.base()));
  }
  queue_.push_back(
      {.kind = Entry::Kind::kEveryDrag, .message = CopyOf(message)});
}

void AppOutbox::DropWindow(std::uint32_t window) {
  std::erase_if(queue_, [window](const Entry &entry) {
    const app::BoxPointer *box = BoxPointerOf(entry.message);
    const app::Region *click = entry.message.has_value()
                                   ? std::get_if<app::Region>(&*entry.message)
                                   : nullptr;
    return (box != nullptr && box->window == window) ||
           (click != nullptr && click->window == window);
  });
  lost_presses_.erase(window);
}

void AppOutbox::Keep(const app::FromWorker &message, app::KeepDrags drags) {
  const auto *drag = DragOf<app::BoxPointer>(message);
  if (drag != nullptr && drags == app::KeepDrags::kEvery) {
    KeepEveryDrag(message, drag->window);
    return;
  }
  if (IsInput(message)) {
    KeepInput(message);
    return;
  }
  if (InFocusedSet(message)) {
    KeepFocused(message);
    return;
  }
  std::erase_if(queue_, [&](const Entry &older) {
    return older.kind == Entry::Kind::kMessage && Same(*older.message, message);
  });
  if (auto copy = CopyOf(message)) {
    queue_.push_back(
        {.kind = Entry::Kind::kMessage, .message = std::move(copy)});
  }
}

void AppOutbox::DropFocusedSet() {
  std::erase_if(queue_, [](const Entry &older) {
    return older.kind == Entry::Kind::kMessage && InFocusedSet(*older.message);
  });
  focused_kept_ = 0;
}

bool AppOutbox::AdmitFocused(const app::FromWorker &message) {
  // A `focused-app` starts a new focused set, which the one kept is not.
  if (std::holds_alternative<app::FocusedApp>(message)) {
    DropFocusedSet();
    focused_dropped_ = false;
    // The core sends this set whole, so there is nothing to ask for.
    menus_lost_ = false;
    return true;
  }
  return !focused_dropped_;
}

void AppOutbox::KeepFocused(const app::FromWorker &message) {
  if (focused_kept_ >= kMaxKeptFocused) {
    // R42: an app's menu may not grow what is kept without bound. The desktop
    // keeps the entries it last showed, and once the connection has taken
    // what is kept, the worker has the core ask again (`WantsMenus`).
    DropFocusedSet();
    focused_dropped_ = true;
    menus_lost_ = true;
    return;
  }
  if (auto copy = CopyOf(message)) {
    queue_.push_back(
        {.kind = Entry::Kind::kMessage, .message = std::move(copy)});
    ++focused_kept_;
  }
}

bool AppOutbox::SendEntry(const Entry &entry) {
  if (entry.kind == Entry::Kind::kSettlePing) {
    return output_->ToApp(app::Ping{entry.serial});
  }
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

bool AppOutbox::Flush(std::vector<std::uint32_t> &pings) {
  while (!queue_.empty()) {
    const Entry &front = queue_.front();
    if (!SendEntry(front)) {
      return false;
    }
    if (front.kind == Entry::Kind::kSettlePing) {
      pings.push_back(front.serial);
    }
    if (front.message.has_value() && InFocusedSet(*front.message) &&
        focused_kept_ > 0) {
      --focused_kept_;
    }
    queue_.pop_front();
  }
  return true;
}

void AppOutbox::Send(const app::FromWorker &message, app::KeepDrags drags,
                     RegionKeeping regions) {
  if (closed_) {
    return;
  }
  gave_ = true;
  if (!Admit(message)) {
    return;
  }
  // A message never goes ahead of one kept before it.
  if (!ping_.has_value() && queue_.empty() && output_->ToApp(message)) {
    return;
  }
  if (const auto kept = KeptOf(message)) {
    if (KeepMessage(messages_, *kept)) {
      queue_.push_back({.kind = Entry::Kind::kKept, .message = std::nullopt});
    }
  } else if (std::holds_alternative<app::Region>(message)
                 ? regions == RegionKeeping::kKept
                 : Keeps(message)) {
    Keep(message, drags);
  }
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

AppOutbox::SettleSend AppOutbox::SendSettlePing(std::uint32_t serial) {
  if (closed_) {
    return SettleSend::kDropped;
  }
  // The watch's due ping goes first, so a kept one holds this one back too.
  if (queue_.empty() && !ping_.has_value() &&
      output_->ToApp(app::Ping{serial})) {
    return SettleSend::kSent;
  }
  const auto kept = std::ranges::count_if(queue_, [](const Entry &entry) {
    return entry.kind == Entry::Kind::kSettlePing;
  });
  if (std::cmp_greater_equal(kept, kMaxKeptSettlePings)) {
    return SettleSend::kDropped;
  }
  queue_.push_back({.kind = Entry::Kind::kSettlePing,
                    .message = std::nullopt,
                    .serial = serial});
  return SettleSend::kKept;
}

std::vector<std::uint32_t> AppOutbox::OnWritable() {
  std::vector<std::uint32_t> taken;
  if (ping_) {
    if (!output_->ToApp(app::Ping{*ping_})) {
      return taken;
    }
    taken.push_back(*ping_);
    ping_.reset();
  }
  static_cast<void>(Flush(taken));
  return taken;
}

bool AppOutbox::TakeGave() { return std::exchange(gave_, false); }

void AppOutbox::Close() {
  closed_ = true;
  queue_.clear();
  static_cast<void>(messages_.Take());
  ping_.reset();
  menus_lost_ = false;
  lost_presses_.clear();
}

}  // namespace solibre::display
