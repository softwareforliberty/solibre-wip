#include "sealed.h"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstddef>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "kit/unique_fd.h"

namespace solibre::display {

namespace {

constexpr int kFixedSeals = F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_SEAL;

// The header names the kernel's bits as it can't include the kernel's header.
static_assert(kSealGrow == F_SEAL_GROW);
static_assert(kSealWrite == F_SEAL_WRITE);

// `fcntl` is variadic, which the checks refuse; these two are its only uses.
bool AddSeals(int fd, int seals) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return ::fcntl(fd, F_ADD_SEALS, seals) == 0;
}

int GetSeals(int fd) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return ::fcntl(fd, F_GET_SEALS);
}

// A memfd that takes seals, of `bytes` bytes.
std::expected<kit::UniqueFd, int> MakeMemfd(std::size_t bytes) {
  kit::UniqueFd fd(::memfd_create("solibre", MFD_ALLOW_SEALING | MFD_CLOEXEC));
  if (!fd.Valid()) {
    return std::unexpected(errno);
  }
  if (::ftruncate(fd.Get(), static_cast<off_t>(bytes)) != 0) {
    return std::unexpected(errno);
  }
  return fd;
}

}  // namespace

Mapping::~Mapping() {
  if (address_ != nullptr) {
    ::munmap(address_, bytes_);
  }
}

Mapping::Mapping(Mapping &&other) noexcept
    : address_(std::exchange(other.address_, nullptr)),
      bytes_(std::exchange(other.bytes_, 0)) {}

Mapping &Mapping::operator=(Mapping &&other) noexcept {
  if (this != &other) {
    if (address_ != nullptr) {
      ::munmap(address_, bytes_);
    }
    address_ = std::exchange(other.address_, nullptr);
    bytes_ = std::exchange(other.bytes_, 0);
  }
  return *this;
}

std::expected<SealedBuffer, int> MakeSealed(std::size_t bytes) {
  auto fd = MakeMemfd(bytes);
  if (!fd.has_value()) {
    return std::unexpected(fd.error());
  }
  void *address =
      ::mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd->Get(), 0);
  if (address == MAP_FAILED) {
    return std::unexpected(errno);
  }
  Mapping mapping(address, bytes);
  if (!AddSeals(fd->Get(), kFixedSeals)) {
    return std::unexpected(errno);
  }
  return SealedBuffer{.fd = std::move(*fd), .mapping = std::move(mapping)};
}

std::expected<kit::UniqueFd, int> SealPieces(
    std::span<const std::string_view> pieces) {
  auto fd = MakeMemfd(0);
  if (!fd.has_value()) {
    return fd;
  }
  // Written with `write`, never mapped, so the write seal can be added.
  for (std::string_view text : pieces) {
    while (!text.empty()) {
      const ssize_t put = ::write(fd->Get(), text.data(), text.size());
      if (put < 0) {
        if (errno == EINTR) {
          continue;
        }
        return std::unexpected(errno);
      }
      text.remove_prefix(static_cast<std::size_t>(put));
    }
  }
  if (!AddSeals(fd->Get(), kFixedSeals | F_SEAL_WRITE)) {
    return std::unexpected(errno);
  }
  return fd;
}

std::expected<kit::UniqueFd, int> SealText(std::string_view text) {
  return SealPieces(std::span<const std::string_view>(&text, 1));
}

std::expected<Mapping, std::string> MapSealed(int fd, std::size_t bytes,
                                              Protection protection,
                                              Seals required) {
  const int seals = GetSeals(fd);
  const int needed = F_SEAL_SHRINK | static_cast<int>(required);
  if (seals < 0 || (seals & needed) != needed) {
    return std::unexpected("buffer is not sealed");
  }
  struct stat info {};
  if (::fstat(fd, &info) != 0 || info.st_size < 0 ||
      std::cmp_less(info.st_size, bytes) || bytes == 0) {
    return std::unexpected("buffer is too small");
  }
  const int prot =
      protection == Protection::kRead ? PROT_READ : (PROT_READ | PROT_WRITE);
  void *address = ::mmap(nullptr, bytes, prot, MAP_SHARED, fd, 0);
  if (address == MAP_FAILED) {
    return std::unexpected("cannot map the buffer");
  }
  return Mapping(address, bytes);
}

std::expected<Mapping, int> MapFile(int fd) {
  struct stat info {};
  if (::fstat(fd, &info) != 0) {
    return std::unexpected(errno);
  }
  const auto bytes = static_cast<std::size_t>(info.st_size);
  void *address = ::mmap(nullptr, bytes, PROT_READ, MAP_PRIVATE, fd, 0);
  if (address == MAP_FAILED) {
    return std::unexpected(errno);
  }
  return Mapping(address, bytes);
}

}  // namespace solibre::display
