#include "app_outbox.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "protocol/app.h"
#include "scene/kept_messages.h"

namespace solibre::display {
namespace {

namespace app = protocol::app;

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
    case scene::MessageKind::kPicked:
      break;
  }
  return app::Picked{kept.item};
}

// Keeps the message again, after those kept.
bool KeepAgain(scene::KeptMessages &messages, const scene::KeptMessage &kept) {
  return kept.kind == scene::MessageKind::kOpen
             ? messages.KeepOpen(kept.path)
             : messages.Keep(kept.kind, kept.item);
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
  return std::holds_alternative<app::Edited>(message) ||
         std::holds_alternative<app::RowsWanted>(message) ||
         std::holds_alternative<app::Resized>(message) ||
         std::holds_alternative<app::FoundApp>(message) ||
         std::holds_alternative<app::AppState>(message) ||
         std::holds_alternative<app::Dismiss>(message) || InFocusedSet(message);
}

bool AppOutbox::Same(const app::FromWorker &kept,
                     const app::FromWorker &message) {
  if (const auto *edited = std::get_if<app::Edited>(&message)) {
    return SameNode(kept, *edited);
  }
  if (const auto *wanted = std::get_if<app::RowsWanted>(&message)) {
    return SameNode(kept, *wanted);
  }
  if (const auto *found = std::get_if<app::FoundApp>(&message)) {
    return SameKey(kept, *found, [](const auto &one) { return one.app; });
  }
  if (const auto *state = std::get_if<app::AppState>(&message)) {
    return SameKey(kept, *state, [](const auto &one) { return one.app; });
  }
  if (std::holds_alternative<app::Dismiss>(message)) {
    return std::holds_alternative<app::Dismiss>(kept);
  }
  const auto *resized = std::get_if<app::Resized>(&message);
  return resized != nullptr &&
         SameKey(kept, *resized, [](const auto &one) { return one.window; });
}

void AppOutbox::Keep(const app::FromWorker &message) {
  // A `focused-app` starts a new focused set, which the one kept is not.
  const bool starts_set = std::holds_alternative<app::FocusedApp>(message);
  std::erase_if(kept_, [&](const app::FromWorker &older) {
    return starts_set ? InFocusedSet(older) : Same(older, message);
  });
  if (auto copy = CopyOf(message)) {
    kept_.push_back(*std::move(copy));
  }
}

bool AppOutbox::SendMessages() {
  const std::vector<scene::KeptMessage> waiting = messages_.Take();
  for (std::size_t sent = 0; sent < waiting.size(); ++sent) {
    if (!output_->ToApp(MessageOf(waiting.at(sent)))) {
      for (std::size_t rest = sent; rest < waiting.size(); ++rest) {
        static_cast<void>(KeepAgain(messages_, waiting.at(rest)));
      }
      return false;
    }
  }
  return true;
}

void AppOutbox::Send(const app::FromWorker &message) {
  if (closed_) {
    return;
  }
  gave_ = true;
  // A message never goes ahead of one kept before it.
  if (WantsWritable() || !output_->ToApp(message)) {
    if (const auto kept = KeptOf(message)) {
      static_cast<void>(KeepAgain(messages_, *kept));
    } else if (Keeps(message)) {
      Keep(message);
    }
  }
}

std::optional<std::uint32_t> AppOutbox::SendPing(std::uint32_t serial) {
  if (closed_) {
    return std::nullopt;
  }
  if (!WantsWritable() && output_->ToApp(app::Ping{serial})) {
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
  if (!SendMessages()) {
    return taken;
  }
  std::size_t sent = 0;
  while (sent < kept_.size() && output_->ToApp(kept_.at(sent))) {
    ++sent;
  }
  kept_.erase(kept_.begin(), kept_.begin() + static_cast<std::ptrdiff_t>(sent));
  return taken;
}

bool AppOutbox::TakeGave() { return std::exchange(gave_, false); }

void AppOutbox::Close() {
  closed_ = true;
  kept_.clear();
  static_cast<void>(messages_.Take());
  ping_.reset();
}

}  // namespace solibre::display
