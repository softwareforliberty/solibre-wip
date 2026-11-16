#include "app_session.h"

#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <variant>

#include "protocol/app.h"

namespace solibre::display {

bool AppSession::Decodes(std::optional<protocol::app::MessageId> id) {
  using protocol::app::MessageId;
  if (joined_ || id == MessageId::kHello || id == MessageId::kJoin) {
    return true;
  }
  just_after_hello_ = false;
  return false;
}

std::expected<AppSession::Step, std::string> AppSession::OnMessage(
    const protocol::app::FromApp &message) {
  if (joined_) {
    return Step::kScene;
  }
  if (const auto *hello = std::get_if<protocol::app::Hello>(&message)) {
    const std::optional<std::uint16_t> agreed = protocol::app::Agree(*hello);
    if (!agreed) {
      return std::unexpected("no common version");
    }
    version_ = *agreed;
    just_after_hello_ = true;
    return Step::kConsumed;
  }
  const auto *join = std::get_if<protocol::app::Join>(&message);
  if (join != nullptr && join->session == session_) {
    if (!just_after_hello_) {
      return std::unexpected("join is not just after a hello");
    }
    joined_ = true;
    return Step::kConsumed;
  }
  // Another session's `join`, which the app made for a worker it had before.
  just_after_hello_ = false;
  return Step::kConsumed;
}

}  // namespace solibre::display
