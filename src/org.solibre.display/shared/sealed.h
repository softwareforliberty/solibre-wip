// Sealed memory (R6, R28): memfds sealed against resizing, the write seal of
// text that must not change, and the mappings of both. Linked by the core, the
// worker and the test client, never by a helper. Not counted in Q4.
#ifndef SOLIBRE_DISPLAY_SHARED_SEALED_H_
#define SOLIBRE_DISPLAY_SHARED_SEALED_H_

#include <cstddef>
#include <expected>
#include <span>
#include <string>
#include <string_view>

#include "kit/unique_fd.h"

namespace solibre::display {

/// An `mmap`, unmapped when it goes out of scope. A moved-from mapping is
/// empty.
class Mapping {
 public:
  Mapping() = default;
  Mapping(void *address, std::size_t bytes)
      : address_(address), bytes_(bytes) {}
  ~Mapping();
  Mapping(const Mapping &) = delete;
  Mapping &operator=(const Mapping &) = delete;
  Mapping(Mapping &&other) noexcept;
  Mapping &operator=(Mapping &&other) noexcept;

  [[nodiscard]] std::byte *Data() const {
    return static_cast<std::byte *>(address_);
  }
  [[nodiscard]] std::size_t Size() const { return bytes_; }
  [[nodiscard]] bool Valid() const { return address_ != nullptr; }

 private:
  void *address_ = nullptr;
  std::size_t bytes_ = 0;
};

/// How a mapping may be used.
enum class Protection { kRead, kReadWrite };

/// The seals a receiver can require of a memfd besides the shrink seal, which
/// it always requires: the kernel's own bits.
using Seals = unsigned;
inline constexpr Seals kNoSeals = 0;
inline constexpr Seals kSealGrow = 4;
inline constexpr Seals kSealWrite = 8;

/// A memfd of the given size, sealed against shrinking, growing and further
/// sealing, and mapped read-write by its maker.
struct SealedBuffer {
  kit::UniqueFd fd;
  Mapping mapping;
};
[[nodiscard]] std::expected<SealedBuffer, int> MakeSealed(std::size_t bytes);

/// A memfd holding `text`, sealed against writing, shrinking, growing and
/// further sealing, so no holder of the descriptor can change it.
[[nodiscard]] std::expected<kit::UniqueFd, int> SealText(std::string_view text);

/// A memfd holding the pieces one after another, sealed as `SealText` seals
/// it, which are written one at a time and never joined.
[[nodiscard]] std::expected<kit::UniqueFd, int> SealPieces(
    std::span<const std::string_view> pieces);

/// Maps the first `bytes` of `fd` after checking (R6) that it is a memfd
/// sealed against shrinking and with the `required` seals, and holds at least
/// `bytes`; the problem text if not. It maps exactly `bytes`.
[[nodiscard]] std::expected<Mapping, std::string> MapSealed(
    int fd, std::size_t bytes, Protection protection, Seals required);

/// Maps a whole file read-only, for fonts.
[[nodiscard]] std::expected<Mapping, int> MapFile(int fd);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SHARED_SEALED_H_
