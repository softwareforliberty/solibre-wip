#include "document_files.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <expected>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <utility>

#include "core/editor_ports.h"

namespace solibre::texteditor {

namespace {

// A descriptor, closed when it goes.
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

std::unexpected<ReadFailure> Failed(ReadFailure::Kind kind, int error = 0) {
  return std::unexpected(ReadFailure{kind, error});
}

// Whether `error` from `open` means the last segment is a symlink, which
// `O_NOFOLLOW` refuses.
bool IsSymlinkRefusal(int error) { return error == ELOOP; }

// A block of `capacity` bytes, or none.
std::unique_ptr<char, FreeBytes> Allocated(std::size_t capacity) {
  // The file's bytes are one block that grows by `realloc` (R22).
  // NOLINTBEGIN(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
  return std::unique_ptr<char, FreeBytes>(
      static_cast<char *>(std::malloc(capacity)));
  // NOLINTEND(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
}

// Grows `block` to `capacity` bytes, keeping what it holds; whether it could.
// A block that could not grow stays as it was.
bool Grown(std::unique_ptr<char, FreeBytes> &block, std::size_t capacity) {
  // NOLINTNEXTLINE(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
  char *const grown = static_cast<char *>(std::realloc(block.get(), capacity));
  if (grown == nullptr) {
    return false;
  }
  // `realloc` freed or moved the old block: the new one is the owner's now.
  [[maybe_unused]] char *const old = block.release();
  block.reset(grown);
  return true;
}

// Reads `descriptor` to its end into `block`, which holds `capacity` bytes and
// grows by `realloc` when the file is longer than it said. Gives the bytes
// read, or why it could not.
std::expected<FileBytes, ReadFailure> ReadAll(int descriptor,
                                              std::size_t capacity) {
  std::unique_ptr<char, FreeBytes> block = Allocated(capacity);
  if (!block) {
    return Failed(ReadFailure::Kind::kNoMemory);
  }
  std::size_t size = 0;
  for (;;) {
    if (size == capacity) {
      if (capacity > std::numeric_limits<std::ptrdiff_t>::max() / 2) {
        return Failed(ReadFailure::Kind::kNoMemory);
      }
      capacity *= 2;
      if (!Grown(block, capacity)) {
        return Failed(ReadFailure::Kind::kNoMemory);
      }
    }
    const std::span<char> room =
        std::span<char>(block.get(), capacity).subspan(size);
    const ssize_t got = ::read(descriptor, room.data(), room.size());
    if (got < 0 && errno == EINTR) {
      continue;
    }
    if (got < 0) {
      return Failed(ReadFailure::Kind::kError, errno);
    }
    if (got == 0) {
      break;
    }
    size += static_cast<std::size_t>(got);
  }
  FileBytes bytes;
  bytes.data = std::move(block);
  bytes.size = size;
  return bytes;
}

}  // namespace

std::expected<FileBytes, ReadFailure> SysDocumentFiles::Read(
    const std::string &path) {
  constexpr int kFlags = O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC;
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  const Descriptor file(::open(path.c_str(), kFlags));
  if (file.Get() < 0) {
    const int error = errno;
    return IsSymlinkRefusal(error) ? Failed(ReadFailure::Kind::kNotAFile)
                                   : Failed(ReadFailure::Kind::kError, error);
  }
  struct stat info {};
  if (::fstat(file.Get(), &info) != 0) {
    return Failed(ReadFailure::Kind::kError, errno);
  }
  if (!S_ISREG(info.st_mode)) {
    return Failed(ReadFailure::Kind::kNotAFile);
  }
  // The size is checked before anything is allocated for it.
  const auto size = static_cast<std::uint64_t>(info.st_size);
  if (size > most_bytes_) {
    return Failed(ReadFailure::Kind::kNoMemory);
  }
  // One byte more than the file says, so that the read that finds its end
  // needs no growth.
  auto read = ReadAll(file.Get(), static_cast<std::size_t>(size) + 1);
  if (read) {
    read->file = FileId{static_cast<std::uint64_t>(info.st_dev),
                        static_cast<std::uint64_t>(info.st_ino)};
  }
  return read;
}

std::expected<FileId, int> SysDocumentFiles::Save(const std::string & /*path*/,
                                                  const TextChunks & /*chunks*/,
                                                  bool /*replace*/) {
  return std::unexpected(0);
}

bool SysDocumentFiles::Exists(const std::string & /*folder*/,
                              const std::string & /*name*/) {
  return false;
}

}  // namespace solibre::texteditor
