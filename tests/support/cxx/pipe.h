// A pipe for the render tests, which stands for a config's descriptor.
#ifndef TESTS_SUPPORT_CXX_PIPE_H_
#define TESTS_SUPPORT_CXX_PIPE_H_

#include <unistd.h>

#include <array>

#include <solibre/toolkit/owned_fd.h>

#include "expect.h"

namespace solibre::testing {

using solibre::testing::Expect;

/// A pipe, which stands for a config's descriptor: its read end is readable
/// while it holds a byte.
class Pipe {
 public:
  Pipe() {
    std::array<int, 2> ends{-1, -1};
    Expect(::pipe(ends.data()) == 0);
    read_.Reset(ends.at(0));
    write_.Reset(ends.at(1));
  }

  /// The read end.
  [[nodiscard]] int Descriptor() const { return read_.Get(); }
  /// Makes the read end readable.
  void Put() const { Expect(::write(write_.Get(), "x", 1) == 1); }
  /// Empties it again.
  void Take() const {
    char byte = 0;
    Expect(::read(read_.Get(), &byte, 1) == 1);
  }

 private:
  solibre::toolkit::OwnedFd read_;
  solibre::toolkit::OwnedFd write_;
};

}  // namespace solibre::testing

#endif  // TESTS_SUPPORT_CXX_PIPE_H_
