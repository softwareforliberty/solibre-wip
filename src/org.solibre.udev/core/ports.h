// The two ports the core reads the world through: the kernel's symlinks and
// its uevent datagrams. The sys/ layer implements them; tests give fakes.
#ifndef SOLIBRE_UDEV_CORE_PORTS_H_
#define SOLIBRE_UDEV_CORE_PORTS_H_

#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>

namespace solibre::udev {

/// Reads symlinks beneath the sysfs root.
class LinkReader {
 public:
  LinkReader() = default;
  virtual ~LinkReader() = default;
  LinkReader(const LinkReader &) = delete;
  LinkReader &operator=(const LinkReader &) = delete;
  LinkReader(LinkReader &&) = delete;
  LinkReader &operator=(LinkReader &&) = delete;

  /// Reads the link at `relative`, a path beneath the root with no leading
  /// slash. Gives the target, `nullopt` when the entry exists but is not a
  /// link, or an errno, `ENOENT` for a missing entry.
  [[nodiscard]] virtual std::expected<std::optional<std::string>, int> ReadLink(
      std::string_view relative) const = 0;
};

/// One datagram of a uevent socket.
struct Datagram {
  /// The message bytes, valid until the next `Receive`.
  std::string_view bytes;
  /// The sender's netlink port id; the kernel's is 0.
  std::uint32_t sender;
  /// Whether the receive buffer cut the message short.
  bool truncated;
};

/// Receives uevent datagrams.
class UeventSource {
 public:
  UeventSource() = default;
  virtual ~UeventSource() = default;
  UeventSource(const UeventSource &) = delete;
  UeventSource &operator=(const UeventSource &) = delete;
  UeventSource(UeventSource &&) = delete;
  UeventSource &operator=(UeventSource &&) = delete;

  /// Gives the next datagram, `nullopt` when none is pending, or an errno.
  [[nodiscard]] virtual std::expected<std::optional<Datagram>, int>
  Receive() = 0;

  /// The descriptor a caller polls for readability.
  [[nodiscard]] virtual int Fd() const = 0;
};

}  // namespace solibre::udev

#endif  // SOLIBRE_UDEV_CORE_PORTS_H_
