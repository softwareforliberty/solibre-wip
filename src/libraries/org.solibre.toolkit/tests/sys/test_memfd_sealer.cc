// Covers: toolkit-demo R3, R56
//
// An image's pixels sealed into a memfd the worker may map: the seals, the
// contents, the descriptor's owner, and the images it refuses.
#include "sys/memfd_sealer.h"

#include <fcntl.h>
#include <sys/stat.h>

#include <cerrno>
#include <cstdint>
#include <cstring>
#include <expected>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "shared/sealed.h"

// The sizes are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner,cppcoreguidelines-pro-type-vararg)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::detail::MemfdSealer;

constexpr int kShrinkGrowSeal = F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_SEAL;

void TestPixelsAreSealedAgainstShrinkingGrowingAndFurtherSealing() {
  MemfdSealer sealer;
  const std::vector<std::uint32_t> pixels{1, 2, 3, 4, 5, 6, 7, 8};
  const auto sealed = sealer.Seal(pixels, 4, 2);

  Expect(sealed.has_value());
  if (!sealed) {
    return;
  }
  const int fd = (*sealed)->Descriptor();
  Expect(fd >= 0);
  const int seals = ::fcntl(fd, F_GET_SEALS);
  Expect((seals & kShrinkGrowSeal) == kShrinkGrowSeal);
  struct stat info {};
  Expect(::fstat(fd, &info) == 0);
  Expect(info.st_size == 32);
  // Further sealing is itself sealed.
  Expect(::fcntl(fd, F_ADD_SEALS, F_SEAL_WRITE) == -1 && errno == EPERM);
}

void TestTheSealedMemoryHoldsThePixelsAsGiven() {
  MemfdSealer sealer;
  const std::vector<std::uint32_t> pixels{0xFF0000FFU, 0x00FF00FFU, 0x0000FFFFU,
                                          0x12345678U};
  const auto sealed = sealer.Seal(pixels, 2, 2);
  Expect(sealed.has_value());
  if (!sealed) {
    return;
  }

  const auto mapping = solibre::display::MapSealed(
      (*sealed)->Descriptor(), 16, solibre::display::Protection::kRead,
      solibre::display::kNoSeals);
  Expect(mapping.has_value());
  if (!mapping) {
    return;
  }
  std::vector<std::uint32_t> held(pixels.size());
  std::memcpy(held.data(), mapping->Data(), 16);
  Expect(held == pixels);
}

void TestEachSealIsItsOwnDescriptorClosedWithItsOwner() {
  MemfdSealer sealer;
  const std::vector<std::uint32_t> pixels{1, 2};
  int fd = -1;
  {
    const auto first = sealer.Seal(pixels, 2, 1);
    const auto second = sealer.Seal(pixels, 2, 1);
    Expect(first.has_value() && second.has_value());
    if (!first || !second) {
      return;
    }
    Expect((*first)->Descriptor() != (*second)->Descriptor());
    fd = (*first)->Descriptor();
    Expect(::fcntl(fd, F_GETFD) >= 0);
  }

  Expect(::fcntl(fd, F_GETFD) == -1 && errno == EBADF);
}

void TestASideBeyondWhatASurfaceMayHaveIsRefused() {
  MemfdSealer sealer;
  const std::vector<std::uint32_t> wide(2049, 0);
  const std::vector<std::uint32_t> largest(2048, 0);
  Expect(sealer.Seal(wide, 2049, 1) == std::unexpected(Error::kOutOfRange));
  Expect(sealer.Seal(wide, 1, 2049) == std::unexpected(Error::kOutOfRange));
  Expect(sealer.Seal(largest, 2048, 1).has_value());
  Expect(sealer.Seal(largest, 1, 2048).has_value());
}

void TestAnEmptyImageOrOneOfTheWrongSizeIsRefused() {
  MemfdSealer sealer;
  const std::vector<std::uint32_t> pixels{1, 2, 3, 4};
  Expect(sealer.Seal(pixels, 0, 4) == std::unexpected(Error::kOutOfRange));
  Expect(sealer.Seal(pixels, 4, 0) == std::unexpected(Error::kOutOfRange));
  Expect(sealer.Seal(pixels, -2, -2) == std::unexpected(Error::kOutOfRange));
  Expect(sealer.Seal(pixels, 3, 2) == std::unexpected(Error::kOutOfRange));
  Expect(sealer.Seal({}, 1, 1) == std::unexpected(Error::kOutOfRange));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner,cppcoreguidelines-pro-type-vararg)

int main() {
  TestPixelsAreSealedAgainstShrinkingGrowingAndFurtherSealing();
  TestTheSealedMemoryHoldsThePixelsAsGiven();
  TestEachSealIsItsOwnDescriptorClosedWithItsOwner();
  TestASideBeyondWhatASurfaceMayHaveIsRefused();
  TestAnEmptyImageOrOneOfTheWrongSizeIsRefused();
  return check_status();
}
