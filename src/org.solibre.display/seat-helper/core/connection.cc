#include "connection.h"

#include <cerrno>
#include <cstdint>
#include <expected>
#include <optional>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "policy.h"
#include "shared/devices.h"
#include "shared/protocol.h"

namespace solibre::display {

namespace {

Handled Refused(int error) {
  Handled handled;
  handled.reply = Reply{ReplyStatus::kError, static_cast<std::uint32_t>(error)};
  return handled;
}

}  // namespace

Connection::Connection(DeviceOps &ops, std::string_view devices_folder)
    : ops_(&ops), devices_folder_(devices_folder) {}

Handled Connection::Handle(const Request &request) {
  if (const auto *open = std::get_if<OpenRequest>(&request)) {
    return Open(*open);
  }
  return Close(std::get<CloseRequest>(request));
}

// The rows of the `open` table, in the spec's order.
Handled Connection::Open(const OpenRequest &request) {
  if (const std::optional<int> error = CheckFlags(request.flags)) {
    return Refused(*error);
  }
  const auto path = ResolveDevicePath(request.path, devices_folder_, *ops_);
  if (!path) {
    return Refused(path.error());
  }
  const auto facts = ops_->Describe(*path);
  if (!facts) {
    return Refused(facts.error());
  }
  const std::optional<DeviceKind> kind = IsAllowedDevice(*facts);
  if (!kind) {
    return Refused(EACCES);
  }
  if (held_.size() >= kMaxHandles) {
    return Refused(EMFILE);
  }
  const auto descriptor = ops_->Open(next_, *facts, *kind, request.flags);
  if (!descriptor) {
    return Refused(descriptor.error());
  }
  Handled handled;
  handled.reply = Reply{ReplyStatus::kOk, next_};
  handled.descriptor = *descriptor;
  held_.insert(next_);
  ++next_;
  return handled;
}

Handled Connection::Close(const CloseRequest &request) {
  if (held_.erase(request.handle) == 0) {
    return Refused(EBADF);
  }
  Handled handled;
  handled.take_back_failure = ops_->TakeBack(request.handle);
  return handled;
}

std::vector<TakeBackFailure> Connection::TakeBackAll() {
  std::vector<TakeBackFailure> failures;
  for (const DeviceHandle handle : held_) {
    if (std::optional<TakeBackFailure> failure = ops_->TakeBack(handle)) {
      failures.push_back(std::move(*failure));
    }
  }
  held_.clear();
  return failures;
}

}  // namespace solibre::display
