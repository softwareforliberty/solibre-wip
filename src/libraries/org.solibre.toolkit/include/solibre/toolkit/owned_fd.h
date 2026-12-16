// An owned file descriptor (toolkit-parts R59): closed when it is destroyed,
// moved and never copied, and given up on request. The one a toolkit app
// holds a descriptor in; it names standard and system headers alone.
#ifndef SOLIBRE_TOOLKIT_OWNED_FD_H_
#define SOLIBRE_TOOLKIT_OWNED_FD_H_

#include <unistd.h>

#include <utility>

namespace solibre::toolkit {

/// Owns a descriptor, or none (-1).
class OwnedFd {
 public:
  OwnedFd() = default;
  /// Takes ownership of `fd`, which is open or -1.
  explicit OwnedFd(int fd) : fd_(fd) {}
  ~OwnedFd() { Reset(); }

  OwnedFd(const OwnedFd &) = delete;
  OwnedFd &operator=(const OwnedFd &) = delete;
  /// Takes `other`'s descriptor, leaving it none.
  OwnedFd(OwnedFd &&other) noexcept : fd_(other.Release()) {}
  /// Closes its own descriptor, then takes `other`'s, leaving it none.
  OwnedFd &operator=(OwnedFd &&other) noexcept {
    if (this != &other) {
      Reset(other.Release());
    }
    return *this;
  }

  /// The descriptor, or -1.
  [[nodiscard]] int Get() const { return fd_; }

  /// Whether a descriptor is held.
  [[nodiscard]] bool Valid() const { return fd_ >= 0; }

  /// Gives up ownership and returns the descriptor, leaving none held.
  [[nodiscard]] int Release() { return std::exchange(fd_, -1); }

  /// Closes the held descriptor, if any, and holds `fd` instead.
  void Reset(int fd = -1) {
    if (fd_ >= 0) {
      ::close(fd_);
    }
    fd_ = fd;
  }

 private:
  int fd_ = -1;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_OWNED_FD_H_
