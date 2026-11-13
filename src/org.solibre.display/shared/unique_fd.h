// An owned file descriptor, closed when it goes out of scope. The one copy for
// both programs of the display bundle, which share only `shared/`.
#ifndef SOLIBRE_DISPLAY_SHARED_UNIQUE_FD_H_
#define SOLIBRE_DISPLAY_SHARED_UNIQUE_FD_H_

#include <unistd.h>

#include <utility>

namespace solibre::display {

/// Owns a descriptor, or none (-1).
class UniqueFd {
 public:
  UniqueFd() = default;
  explicit UniqueFd(int fd) : fd_(fd) {}
  ~UniqueFd() {
    if (fd_ >= 0) {
      ::close(fd_);
    }
  }

  UniqueFd(const UniqueFd &) = delete;
  UniqueFd &operator=(const UniqueFd &) = delete;
  UniqueFd(UniqueFd &&other) noexcept : fd_(std::exchange(other.fd_, -1)) {}
  UniqueFd &operator=(UniqueFd &&other) noexcept {
    Reset(other.Release());
    return *this;
  }

  /// Closes the held descriptor, if any, and holds `fd` instead.
  void Reset(int fd = -1) { UniqueFd(fd).Swap(*this); }

  void Swap(UniqueFd &other) noexcept { std::swap(fd_, other.fd_); }

  /// Gives up ownership and returns the descriptor.
  int Release() { return std::exchange(fd_, -1); }

  /// Whether a descriptor is held.
  [[nodiscard]] bool Valid() const { return fd_ >= 0; }

  /// The descriptor, or -1.
  [[nodiscard]] int Get() const { return fd_; }

 private:
  int fd_ = -1;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SHARED_UNIQUE_FD_H_
