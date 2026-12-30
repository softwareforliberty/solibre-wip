#include "connection.h"

#include <cerrno>
#include <cstdint>
#include <expected>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "policy.h"
#include "protocol/devices.h"
#include "shared/devices.h"

namespace solibre::display {

namespace {

Handled Refused(int error) {
  const protocol::devices::Reply reply{
      .status = protocol::devices::ReplyStatus::kError,
      .value = static_cast<std::uint32_t>(error)};
  return Handled{.reply = reply,
                 .descriptor = std::nullopt,
                 .take_back_failure = std::nullopt,
                 .made_later = std::nullopt};
}

}  // namespace

Connection::Connection(DeviceOps &ops, std::string_view devices_folder)
    : ops_(&ops), devices_folder_(devices_folder) {}

// The rows of the `open` table, in the spec's order.
Handled Connection::Handle(const protocol::devices::Open &request) {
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
    Handled refused = Refused(descriptor.error().error);
    refused.made_later = descriptor.error().made_later;
    return refused;
  }
  const Handled handled{
      .reply =
          protocol::devices::Reply{
              .status = protocol::devices::ReplyStatus::kOk, .value = next_},
      .descriptor = *descriptor,
      .take_back_failure = std::nullopt,
      .made_later = std::nullopt};
  held_.insert(next_++);
  return handled;
}

Handled Connection::Handle(const protocol::devices::Close &request) {
  if (held_.erase(request.handle) == 0) {
    return Refused(EBADF);
  }
  return Handled{.reply = protocol::devices::Reply{},
                 .descriptor = std::nullopt,
                 .take_back_failure = ops_->TakeBack(request.handle),
                 .made_later = std::nullopt};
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
