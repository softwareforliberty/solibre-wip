#include "app_outbox.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "protocol/app.h"

namespace solibre::display {
namespace {

namespace app = protocol::app;

}  // namespace

bool AppOutbox::Keeps(const app::FromWorker &message) {
  return std::holds_alternative<app::Edited>(message) ||
         std::holds_alternative<app::RowsWanted>(message) ||
         std::holds_alternative<app::Resized>(message);
}

bool AppOutbox::Same(const app::FromWorker &kept,
                     const app::FromWorker &message) {
  if (const auto *edited = std::get_if<app::Edited>(&message)) {
    const auto *other = std::get_if<app::Edited>(&kept);
    return other != nullptr && other->window == edited->window &&
           other->node == edited->node;
  }
  if (const auto *wanted = std::get_if<app::RowsWanted>(&message)) {
    const auto *other = std::get_if<app::RowsWanted>(&kept);
    return other != nullptr && other->window == wanted->window &&
           other->node == wanted->node;
  }
  const auto *resized = std::get_if<app::Resized>(&message);
  const auto *other = std::get_if<app::Resized>(&kept);
  return resized != nullptr && other != nullptr &&
         other->window == resized->window;
}

void AppOutbox::Keep(const app::FromWorker &message) {
  std::erase_if(kept_, [&message](const app::FromWorker &older) {
    return Same(older, message);
  });
  kept_.push_back(message);
}

void AppOutbox::Send(const app::FromWorker &message) {
  if (closed_) {
    return;
  }
  gave_ = true;
  // A message never goes ahead of one kept before it.
  if (WantsWritable() || !output_->ToApp(message)) {
    if (Keeps(message)) {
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
  ping_.reset();
}

}  // namespace solibre::display
