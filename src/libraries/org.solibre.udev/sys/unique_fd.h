// An owned file descriptor, closed when it goes out of scope.
#ifndef SOLIBRE_UDEV_SYS_UNIQUE_FD_H_
#define SOLIBRE_UDEV_SYS_UNIQUE_FD_H_

#include <unistd.h>

#include <utility>

namespace solibre::udev {

/// Owns a descriptor, or none (-1).
class UniqueFd {
 public:
  UniqueFd() = default;
  explicit UniqueFd(int fd) : fd_(fd) {}
  ~UniqueFd() { Reset(); }

  UniqueFd(const UniqueFd &) = delete;
  UniqueFd &operator=(const UniqueFd &) = delete;
  UniqueFd(UniqueFd &&other) noexcept : fd_(other.Release()) {}
  UniqueFd &operator=(UniqueFd &&other) noexcept {
    if (this != &other) {
      Reset(other.Release());
    }
    return *this;
  }

  /// The descriptor, or -1.
  [[nodiscard]] int Get() const { return fd_; }

  /// Whether a descriptor is held.
  [[nodiscard]] bool Valid() const { return fd_ >= 0; }

  /// Gives up ownership and returns the descriptor.
  int Release() { return std::exchange(fd_, -1); }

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

}  // namespace solibre::udev

#endif  // SOLIBRE_UDEV_SYS_UNIQUE_FD_H_
