// A uevent source that gives a script of messages, for the tests of the
// monitors (R23, R24).
#ifndef SOLIBRE_UDEV_TESTS_SCRIPTED_SOURCE_H_
#define SOLIBRE_UDEV_TESTS_SCRIPTED_SOURCE_H_

#include <cstdint>
#include <deque>
#include <expected>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "core/ports.h"

namespace solibre::udev {

/// The kernel's netlink port id, and another sender's.
inline constexpr std::uint32_t kKernelPort = 0;
inline constexpr std::uint32_t kUserspacePort = 1234;

/// One scripted receive: a datagram, or an errno.
struct Scripted {
  std::string bytes;
  std::uint32_t sender = kKernelPort;
  bool truncated = false;
  int error = 0;
};

/// A source that gives its script in order, then reports nothing pending.
class ScriptedSource : public UeventSource {
 public:
  /// The descriptor `Fd` gives.
  static constexpr int kFd = 42;

  explicit ScriptedSource(std::deque<Scripted> script)
      : script_(std::move(script)) {}

  [[nodiscard]] std::expected<std::optional<Datagram>, int> Receive() override {
    if (script_.empty()) {
      return std::optional<Datagram>();
    }
    current_ = std::move(script_.front());
    script_.pop_front();
    if (current_.error != 0) {
      return std::unexpected(current_.error);
    }
    return Datagram{.bytes = current_.bytes,
                    .sender = current_.sender,
                    .truncated = current_.truncated};
  }

  [[nodiscard]] int Fd() const override { return kFd; }

 private:
  std::deque<Scripted> script_;
  Scripted current_;
};

/// A kernel message: the pairs, each ended by a NUL.
inline Scripted Kernel(std::initializer_list<std::string_view> pairs) {
  Scripted message;
  for (const std::string_view pair : pairs) {
    message.bytes.append(pair);
    message.bytes.push_back('\0');
  }
  return message;
}

}  // namespace solibre::udev

#endif  // SOLIBRE_UDEV_TESTS_SCRIPTED_SOURCE_H_
