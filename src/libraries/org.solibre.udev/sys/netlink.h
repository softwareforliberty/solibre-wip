// The kernel's uevent socket (R23, R24).
#ifndef SOLIBRE_UDEV_SYS_NETLINK_H_
#define SOLIBRE_UDEV_SYS_NETLINK_H_

#include <expected>
#include <optional>
#include <utility>
#include <vector>

#include "core/ports.h"
#include "kit/unique_fd.h"

namespace solibre::udev {

/// A non-blocking, close-on-exec `NETLINK_KOBJECT_UEVENT` socket, bound to
/// the groups given. It reports each datagram's sender and whether it was
/// truncated, and leaves R24's checks to the core.
class NetlinkSource : public UeventSource {
 public:
  NetlinkSource(NetlinkSource &&other) noexcept
      : fd_(std::move(other.fd_)), buffer_(std::move(other.buffer_)) {}
  NetlinkSource(const NetlinkSource &) = delete;
  NetlinkSource &operator=(const NetlinkSource &) = delete;
  NetlinkSource &operator=(NetlinkSource &&) = delete;
  ~NetlinkSource() override = default;

  /// Opens the socket and binds it to the groups in the mask `groups`; the
  /// kernel's uevents are group 1.
  [[nodiscard]] static std::expected<NetlinkSource, int> Open(unsigned groups);

  /// Gives the next datagram, `nullopt` when none is pending, or an errno. A
  /// datagram longer than the buffer is cut short and marked truncated. The
  /// bytes are valid until the next call.
  [[nodiscard]] std::expected<std::optional<Datagram>, int> Receive() override;

  [[nodiscard]] int Fd() const override { return fd_.Get(); }

 private:
  explicit NetlinkSource(kit::UniqueFd fd);

  kit::UniqueFd fd_;
  std::vector<char> buffer_;
};

}  // namespace solibre::udev

#endif  // SOLIBRE_UDEV_SYS_NETLINK_H_
