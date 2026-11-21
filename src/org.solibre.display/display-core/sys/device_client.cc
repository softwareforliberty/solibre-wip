#include "sys/device_client.h"

#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include "protocol/devices.h"
#include "shared/transport.h"
#include "shared/unique_fd.h"
#include "sys/helper_connection.h"
#include "sys/helper_read.h"
#include "sys/pending_change.h"

namespace solibre::display {

namespace {

namespace devices = protocol::devices;

// The longest path an `open` carries: the schema's `max` for its path.
constexpr std::size_t kMaxOpenPath = 255;

// How long libinput's callbacks wait for their reply (R16).
constexpr std::chrono::milliseconds kReplyWait{250};

}  // namespace

std::expected<std::unique_ptr<DeviceClient>, int> DeviceClient::Create(
    std::string path, Clock *clock) {
  auto connection = Connection::Create(std::move(path), clock);
  if (!connection) {
    return std::unexpected(connection.error());
  }
  // The constructor is private, which `std::make_unique` cannot reach.
  return std::unique_ptr<DeviceClient>(
      new DeviceClient(*std::move(connection)));
}

std::expected<void, int> DeviceClient::ConnectAtStart(double started_at) {
  auto connected = connection_.ConnectAtStart(started_at);
  if (!connected && connected.error() == EPROTO) {
    pending_.Found(connection_, false, "the helper's hello was refused");
  }
  return connected;
}

void DeviceClient::Drain(bool ended, std::string problem,
                         std::optional<devices::FromHelper> *answer) {
  const bool drained = connection_.Drain(
      [this, &problem,
       answer](std::expected<devices::FromHelper, DecodeError> message) {
        if (!message) {
          Note(problem, message.error().problem);
        } else if (pending_.Stopped()) {
          Note(problem, kAfterStopping);
        } else if (std::holds_alternative<devices::Stopping>(*message)) {
          pending_.SawStopping();
        } else if (answer != nullptr && !answer->has_value()) {
          *answer = *std::move(message);
        } else {
          Note(problem, "a message nobody asked for");
        }
        return problem.empty();
      });
  pending_.Found(connection_, ended || drained, std::move(problem));
}

void DeviceClient::OnReadable() { Drain(false, {}); }

std::expected<void, int> DeviceClient::Transmit(
    const std::expected<Outgoing, EncodeError> &packet) {
  if (!connection_.Connected()) {
    return std::unexpected(ENODEV);
  }
  if (!packet) {
    return std::unexpected(EINVAL);
  }
  if (!connection_.Send(*packet)) {
    // A failed send is the end of the connection, which the drain confirms.
    Drain(true, {});
    return std::unexpected(ENODEV);
  }
  return {};
}

std::expected<devices::FromHelper, int> DeviceClient::AwaitAnswer() {
  while (true) {
    auto message = connection_.Read(kReplyWait);
    if (message && pending_.Stopped()) {
      Drain(false, std::string(kAfterStopping));
      return std::unexpected(EPROTO);
    }
    if (message && std::holds_alternative<devices::Stopping>(*message)) {
      pending_.SawStopping();
      continue;
    }
    if (message) {
      return *std::move(message);
    }
    const ReadFailure &failure = message.error();
    if (failure.error == ETIMEDOUT) {
      Drain(false,
            "no reply within " + std::to_string(kReplyWait.count()) + " ms");
      return std::unexpected(ETIMEDOUT);
    }
    if (failure.error == EPROTO) {
      Drain(false, failure.problem);
      return std::unexpected(EPROTO);
    }
    // The connection ended: a reply that arrived before the end is the answer.
    std::optional<devices::FromHelper> answer;
    Drain(true, {}, &answer);
    if (!answer) {
      return std::unexpected(ENODEV);
    }
    return *std::move(answer);
  }
}

std::expected<DeviceHandle, int> DeviceClient::Open(const std::string &path,
                                                    int flags) {
  if (path.size() > kMaxOpenPath) {
    return std::unexpected(ENAMETOOLONG);
  }
  const auto request = devices::Encode(
      devices::Open{static_cast<std::uint32_t>(flags & ~O_CLOEXEC), path});
  if (const auto sent = Transmit(request); !sent) {
    return std::unexpected(sent.error());
  }
  auto answer = AwaitAnswer();
  if (!answer) {
    return std::unexpected(answer.error());
  }
  if (auto *opened = std::get_if<devices::Opened>(&*answer)) {
    return DeviceHandle{std::move(opened->descriptor), opened->handle,
                        Generation()};
  }
  const auto *reply = std::get_if<devices::Reply>(&*answer);
  if (reply != nullptr && reply->status == devices::ReplyStatus::kError) {
    return std::unexpected(static_cast<int>(reply->value));
  }
  // An `ok` where `opened` belongs, or a message of another kind.
  Drain(false, "an open was answered with something other than opened");
  return std::unexpected(EPROTO);
}

void DeviceClient::GiveBack(std::uint32_t handle) {
  if (!Transmit(devices::Encode(devices::Close{handle}))) {
    return;
  }
  const auto answer = AwaitAnswer();
  if (answer && !std::holds_alternative<devices::Reply>(*answer)) {
    Drain(false, "a close was answered with something other than a reply");
  }
}

void DeviceClient::Close(DeviceHandle device) {
  // The device that an older connection opened is not the helper's now.
  if (device.generation == Generation() && connection_.Connected()) {
    GiveBack(device.handle);
  }
}

std::expected<int, int> DeviceClient::OpenRestricted(const std::string &path,
                                                     int flags) {
  auto device = Open(path, flags);
  if (!device) {
    return std::unexpected(device.error());
  }
  const int fd = device->fd.Release();
  restricted_[fd] = {device->handle, device->generation};
  return fd;
}

void DeviceClient::CloseRestricted(int fd) {
  const auto found = restricted_.find(fd);
  if (found != restricted_.end()) {
    if (found->second.second == Generation() && connection_.Connected()) {
      GiveBack(found->second.first);
    }
    restricted_.erase(found);
  }
  ::close(fd);
}

}  // namespace solibre::display
