// A fake port for the device helper's tests: a fixed set of devices, the links
// the path rows read, and a record of what the connection asked of it.
#ifndef SOLIBRE_DISPLAY_TESTS_DEVICE_FAKE_OPS_H_
#define SOLIBRE_DISPLAY_TESTS_DEVICE_FAKE_OPS_H_

#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/connection.h"
#include "core/policy.h"
#include "shared/devices.h"

namespace solibre::display {

inline constexpr std::string_view kFakeDevicesFolder = "/virtual/devices";
inline constexpr std::string_view kFakeCard = "/virtual/devices/dri/card0";
inline constexpr std::string_view kFakeEvent = "/virtual/devices/input/event3";
inline constexpr std::uint64_t kFakeRdev = 0x1234;
// The numbers the fake gives as descriptors when it opens no real one.
inline constexpr int kFakeDescriptorBase = 100;
inline constexpr std::string_view kFakeMouse = "/virtual/devices/input/mouse0";

/// A port over a fixed set of devices, recording what the connection asks.
class FakeOps : public DeviceOps {
 public:
  FakeOps() {
    AddDevice(kFakeCard, DeviceLink{"drm", "card0"});
    AddDevice(kFakeEvent, DeviceLink{"input", "event3"});
    AddDevice(kFakeMouse, DeviceLink{"input", "mouse0"});
    AddDevice("/virtual/devices/dri", std::nullopt, false);
    paths_.insert("/virtual");
    paths_.insert("/virtual/devices");
    paths_.insert("/virtual/devices/input");
    paths_.insert("/etc");
    links_["/virtual/devices/by-name"] = "/virtual/devices/input/event3";
    links_["/virtual/devices/out"] = "/etc";
  }

  void AddDevice(std::string_view path, std::optional<DeviceLink> link,
                 bool character = true) {
    DeviceFacts facts;
    facts.path = std::string(path);
    facts.character_device = character;
    facts.rdev = kFakeRdev;
    facts.link = std::move(link);
    facts_[facts.path] = facts;
    paths_.insert(facts.path);
  }

  [[nodiscard]] std::expected<std::optional<std::string>, int> ReadLink(
      std::string_view path) const override {
    const std::string key(path);
    if (links_.contains(key)) {
      return links_.at(key);
    }
    if (paths_.contains(key)) {
      return std::nullopt;
    }
    return std::unexpected(ENOENT);
  }

  [[nodiscard]] std::expected<DeviceFacts, int> Describe(
      std::string_view path) override {
    described_.emplace_back(path);
    if (describe_error_ != 0) {
      return std::unexpected(describe_error_);
    }
    return facts_.at(std::string(path));
  }

  [[nodiscard]] std::expected<int, OpenRefused> Open(
      DeviceHandle handle, const DeviceFacts &facts, DeviceKind kind,
      std::uint32_t flags) override {
    opened_.push_back(Call{handle, facts.path, kind, flags});
    if (open_error_ != 0) {
      return std::unexpected(OpenRefused{open_error_, made_later_});
    }
    if (!real_descriptors_) {
      return kFakeDescriptorBase + static_cast<int>(handle);
    }
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
    const int fd = ::open("/dev/null", O_RDWR | O_CLOEXEC);
    descriptors_[handle] = fd;
    return fd;
  }

  [[nodiscard]] std::optional<TakeBackFailure> TakeBack(
      DeviceHandle handle) override {
    taken_back_.push_back(handle);
    if (on_take_back_) {
      on_take_back_(handle);
    }
    if (descriptors_.contains(handle)) {
      ::close(descriptors_.at(handle));
      descriptors_.erase(handle);
    }
    if (take_back_errors_.contains(handle)) {
      return TakeBackFailure{"device" + std::to_string(handle),
                             take_back_errors_.at(handle)};
    }
    return std::nullopt;
  }

  struct Call {
    DeviceHandle handle;
    std::string path;
    DeviceKind kind;
    std::uint32_t flags;
  };

  [[nodiscard]] const std::vector<Call> &Opened() const { return opened_; }
  [[nodiscard]] const std::vector<DeviceHandle> &TakenBack() const {
    return taken_back_;
  }
  [[nodiscard]] const std::vector<std::string> &Described() const {
    return described_;
  }
  void FailTakeBack(DeviceHandle handle, int error) {
    take_back_errors_[handle] = error;
  }
  void FailDescribe(int error) { describe_error_ = error; }
  void FailOpen(int error) { open_error_ = error; }
  /// The failed open also says the folder it was in was made after the start.
  void FailOpenMadeLater(int error, std::string folder) {
    open_error_ = error;
    made_later_ = std::move(folder);
  }
  /// Opens give a real descriptor of /dev/null, closed by the take-back.
  void UseRealDescriptors() { real_descriptors_ = true; }
  /// Called, in the thread that takes a device back, as each take-back starts.
  void OnTakeBack(std::function<void(DeviceHandle)> callback) {
    on_take_back_ = std::move(callback);
  }

 private:
  bool real_descriptors_ = false;
  std::function<void(DeviceHandle)> on_take_back_;
  std::map<DeviceHandle, int> descriptors_;
  std::vector<Call> opened_;
  std::vector<DeviceHandle> taken_back_;
  std::vector<std::string> described_;
  std::map<DeviceHandle, int> take_back_errors_;
  int describe_error_ = 0;
  int open_error_ = 0;
  std::optional<std::string> made_later_;
  std::map<std::string, DeviceFacts> facts_;
  std::set<std::string> paths_;
  std::map<std::string, std::string> links_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_TESTS_DEVICE_FAKE_OPS_H_
