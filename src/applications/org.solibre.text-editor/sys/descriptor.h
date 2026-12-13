// A file descriptor that closes when it goes (text-editor R22, R24).
#ifndef SOLIBRE_TEXT_EDITOR_SYS_DESCRIPTOR_H_
#define SOLIBRE_TEXT_EDITOR_SYS_DESCRIPTOR_H_

#include <unistd.h>

namespace solibre::texteditor {

/// A descriptor, closed when it goes. A negative one is held and not closed.
class Descriptor {
 public:
  explicit Descriptor(int fd) : fd_(fd) {}
  Descriptor(const Descriptor &) = delete;
  Descriptor &operator=(const Descriptor &) = delete;
  Descriptor(Descriptor &&) = delete;
  Descriptor &operator=(Descriptor &&) = delete;
  ~Descriptor() {
    if (fd_ >= 0) {
      ::close(fd_);
    }
  }

  [[nodiscard]] int Get() const { return fd_; }

 private:
  int fd_;
};

}  // namespace solibre::texteditor

#endif  // SOLIBRE_TEXT_EDITOR_SYS_DESCRIPTOR_H_
