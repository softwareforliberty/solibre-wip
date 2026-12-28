#include "app_outbox.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "protocol/app.h"
#include "scene/kept_messages.h"
#include "scene/limits.h"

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
                  app::TextStep>(message) ||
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
    queue_.push_back({Entry::Kind::kMessage, app::FromWorker{step}});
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
                                                  app::UndoChange::kCleared}}});
}

void AppOutbox::Keep(const app::FromWorker &message) {
  if (const auto *step = std::get_if<app::TextStep>(&message)) {
    KeepTextStep(*step);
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
  queue_.erase(dropped, queue_.end());
  if (auto copy = CopyOf(message)) {
    queue_.push_back({Entry::Kind::kMessage, std::move(copy)});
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

bool AppOutbox::Flush() {
  while (!queue_.empty()) {
    const Entry &front = queue_.front();
    if (!SendEntry(front)) {
      return false;
    }
    queue_.pop_front();
  }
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
    if (KeepMessage(messages_, *kept)) {
      queue_.push_back({Entry::Kind::kKept, std::nullopt});
    }
  } else if (Keeps(message)) {
    Keep(message);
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

std::optional<std::uint32_t> AppOutbox::OnWritable() {
  std::optional<std::uint32_t> taken;
  if (ping_) {
    if (!output_->ToApp(app::Ping{*ping_})) {
      return std::nullopt;
    }
    taken = ping_;
    ping_.reset();
  }
  static_cast<void>(Flush());
  return taken;
}

bool AppOutbox::TakeGave() { return std::exchange(gave_, false); }

void AppOutbox::Close() {
  closed_ = true;
  queue_.clear();
  static_cast<void>(messages_.Take());
  ping_.reset();
}

}  // namespace solibre::display
