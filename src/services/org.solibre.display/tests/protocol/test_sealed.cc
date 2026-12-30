// Covers: scene-workers R6, R28
//
// The shared sealed memory: sealed and unsealed memfds, a memfd that is too
// short, a missing required seal, the write seal of `SealText`, and a
// `Mapping` that has been moved from.
#include "shared/sealed.h"

#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstring>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "../../../../../tests/support/check.h"
#include "kit/unique_fd.h"

// The values below are test data: sizes and seal bits, and the kernel's
// constants come from headers the checks don't see them in.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

using solibre::display::kNoSeals;
using solibre::display::kSealGrow;
using solibre::display::kSealWrite;
using solibre::display::MakeSealed;
using solibre::display::MapFile;
using solibre::display::Mapping;
using solibre::display::MapSealed;
using solibre::display::Protection;
using solibre::display::SealedBuffer;
using solibre::display::SealPieces;
using solibre::display::SealText;
using solibre::kit::UniqueFd;

constexpr std::size_t kPage = 4096;

int SealsOf(int fd) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return ::fcntl(fd, F_GET_SEALS);
}

UniqueFd Memfd(std::size_t bytes, bool sealable) {
  UniqueFd fd(::memfd_create("test", sealable ? MFD_ALLOW_SEALING : 0));
  CHECK(fd.Valid());
  CHECK(::ftruncate(fd.Get(), static_cast<off_t>(bytes)) == 0);
  return fd;
}

// Whether `address` is mapped: msync of an address that isn't fails with
// ENOMEM.
bool IsMapped(const std::byte *address, std::size_t bytes) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
  return ::msync(const_cast<std::byte *>(address), bytes, MS_ASYNC) == 0;
}

std::string_view TextOf(const Mapping &mapping) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  return {reinterpret_cast<const char *>(mapping.Data()), mapping.Size()};
}

// A sealed buffer of `bytes` bytes; nothing, and a failed check, when none can
// be made.
std::optional<SealedBuffer> MadeSealed(std::size_t bytes) {
  auto made = MakeSealed(bytes);
  CHECK(made.has_value());
  if (!made) {
    return std::nullopt;
  }
  return *std::move(made);
}

// A sealed buffer of a page, and one of two.
struct PageAndTwo {
  SealedBuffer one;
  SealedBuffer two;
};

std::optional<PageAndTwo> MadePageAndTwo() {
  auto one = MadeSealed(kPage);
  auto two = MadeSealed(2 * kPage);
  if (!one || !two) {
    return std::nullopt;
  }
  return PageAndTwo{.one = *std::move(one), .two = *std::move(two)};
}

void TestMakeSealedGivesASealedMappedBuffer() {
  const auto made = MakeSealed(kPage);

  CHECK(made.has_value());
  if (!made.has_value()) {
    return;
  }
  CHECK(made->mapping.Valid());
  CHECK(made->mapping.Size() == kPage);
  const int seals = SealsOf(made->fd.Get());
  CHECK((seals & F_SEAL_SHRINK) != 0);
  CHECK((seals & F_SEAL_GROW) != 0);
  CHECK((seals & F_SEAL_SEAL) != 0);
}

void TestWhatTheMakerWritesTheReceiverSees() {
  auto made = MadeSealed(kPage);
  if (!made) {
    return;
  }
  std::memcpy(made->mapping.Data(), "pixels", 7);

  const auto seen =
      MapSealed(made->fd.Get(), kPage, Protection::kRead, kNoSeals);

  CHECK(seen.has_value());
  if (seen.has_value()) {
    CHECK(std::string(TextOf(*seen).substr(0, 6)) == "pixels");
  }
}

void TestASealedMemfdMapsExactlyTheBytesAsked() {
  const auto made = MakeSealed(2 * kPage);
  CHECK(made.has_value());
  if (!made.has_value()) {
    return;
  }

  const auto mapped =
      MapSealed(made->fd.Get(), kPage, Protection::kRead, kNoSeals);

  CHECK(mapped.has_value());
  if (mapped.has_value()) {
    CHECK(mapped->Size() == kPage);
  }
}

void TestAnUnsealedMemfdIsRefused() {
  const UniqueFd fd = Memfd(kPage, true);

  const auto mapped = MapSealed(fd.Get(), kPage, Protection::kRead, kNoSeals);

  CHECK(!mapped.has_value());
  if (!mapped.has_value()) {
    CHECK(!mapped.error().empty());
  }
}

void TestAMemfdThatCannotBeSealedIsRefused() {
  const UniqueFd fd = Memfd(kPage, false);

  const auto mapped = MapSealed(fd.Get(), kPage, Protection::kRead, kNoSeals);

  CHECK(!mapped.has_value());
}

void TestAShortMemfdIsRefused() {
  auto made = MadeSealed(kPage);
  if (!made) {
    return;
  }

  const auto mapped =
      MapSealed(made->fd.Get(), kPage + 1, Protection::kRead, kNoSeals);

  CHECK(!mapped.has_value());
}

void TestAMapOfNoBytesIsRefused() {
  auto made = MadeSealed(kPage);
  if (!made) {
    return;
  }

  const auto mapped = MapSealed(made->fd.Get(), 0, Protection::kRead, kNoSeals);

  CHECK(!mapped.has_value());
}

void TestAPipeAndABadDescriptorAreRefused() {
  std::array<int, 2> fds{};
  CHECK(::pipe(fds.data()) == 0);
  const UniqueFd read_end(fds[0]);
  const UniqueFd write_end(fds[1]);

  const auto pipe = MapSealed(read_end.Get(), 1, Protection::kRead, kNoSeals);
  const auto bad = MapSealed(-1, 1, Protection::kRead, kNoSeals);

  CHECK(!pipe.has_value());
  CHECK(!bad.has_value());
}

void TestAMissingRequiredSealIsRefused() {
  auto made = MadeSealed(kPage);
  if (!made) {
    return;
  }

  const auto mapped =
      MapSealed(made->fd.Get(), kPage, Protection::kRead, kSealWrite);

  CHECK(!mapped.has_value());
}

void TestSealTextHoldsTheText() {
  const std::string text = "theme { }";

  const auto sealed = SealText(text);

  CHECK(sealed.has_value());
  if (!sealed.has_value()) {
    return;
  }
  const auto mapped =
      MapSealed(sealed->Get(), text.size(), Protection::kRead, kSealWrite);
  CHECK(mapped.has_value());
  if (mapped.has_value()) {
    CHECK(TextOf(*mapped) == text);
  }
}

// Checks that the memfd is sealed against every change: write, shrink, grow
// and the seals themselves.
void CheckSealedAgainstEveryChange(int fd) {
  const int seals = SealsOf(fd);
  CHECK((seals & F_SEAL_WRITE) != 0);
  CHECK((seals & F_SEAL_SHRINK) != 0);
  CHECK((seals & F_SEAL_GROW) != 0);
  CHECK((seals & F_SEAL_SEAL) != 0);
}

// Checks that `sealed` is a memfd with no bytes, sealed against writing.
template <typename Sealed>
void CheckEmptyAndWriteSealed(const Sealed &sealed) {
  CHECK(sealed.has_value());
  if (sealed.has_value()) {
    CHECK(::lseek(sealed->Get(), 0, SEEK_END) == 0);
    CHECK((SealsOf(sealed->Get()) & F_SEAL_WRITE) != 0);
  }
}

void TestSealTextIsSealedAgainstEveryChange() {
  const auto sealed = SealText("theme { }");
  CHECK(sealed.has_value());
  if (!sealed.has_value()) {
    return;
  }

  CheckSealedAgainstEveryChange(sealed->Get());
}

void TestNoHolderCanChangeSealedText() {
  const auto sealed = SealText("theme { }");
  CHECK(sealed.has_value());
  if (!sealed.has_value()) {
    return;
  }

  CHECK(::write(sealed->Get(), "x", 1) < 0);
  CHECK(::ftruncate(sealed->Get(), 1) != 0);
  const void *writable =
      ::mmap(nullptr, 1, PROT_READ | PROT_WRITE, MAP_SHARED, sealed->Get(), 0);
  CHECK(writable == MAP_FAILED);
}

void TestSealTextOfNothingIsAnEmptySealedMemfd() {
  const auto sealed = SealText({});

  CheckEmptyAndWriteSealed(sealed);
}

// Covers: text-editor R9: the pieces of a long text go into one write-sealed
// memfd in order, without being joined first.
void TestSealPiecesHoldsThePiecesInOrderUnderEverySeal() {
  const std::array<std::string_view, 4> pieces{"one ", "", "two ", "three"};

  const auto sealed = SealPieces(pieces);

  CHECK(sealed.has_value());
  if (!sealed.has_value()) {
    return;
  }
  const auto mapped =
      MapSealed(sealed->Get(), 13, Protection::kRead, kSealWrite);
  CHECK(mapped.has_value());
  if (mapped.has_value()) {
    CHECK(TextOf(*mapped) == "one two three");
  }
}

void TestSealPiecesIsSealedAgainstEveryChange() {
  const std::array<std::string_view, 2> pieces{"one ", "two"};
  const auto sealed = SealPieces(pieces);
  CHECK(sealed.has_value());
  if (!sealed.has_value()) {
    return;
  }

  CheckSealedAgainstEveryChange(sealed->Get());
  CHECK(::write(sealed->Get(), "x", 1) < 0);
}

void TestSealPiecesOfNoPiecesIsAnEmptySealedMemfd() {
  const auto sealed = SealPieces({});

  CheckEmptyAndWriteSealed(sealed);
}

void TestSealPiecesTakesPiecesLongerThanAPipe() {
  const std::string big(3 << 20, 'z');
  const std::array<std::string_view, 2> pieces{big, big};

  const auto sealed = SealPieces(pieces);

  CHECK(sealed.has_value());
  if (sealed.has_value()) {
    CHECK(::lseek(sealed->Get(), 0, SEEK_END) ==
          static_cast<off_t>(big.size() * 2));
  }
}

void TestRequiredSealsAreMetBySealText() {
  const auto sealed = SealText("abc");
  CHECK(sealed.has_value());
  if (!sealed.has_value()) {
    return;
  }

  const auto write = MapSealed(sealed->Get(), 3, Protection::kRead, kSealWrite);
  const auto both =
      MapSealed(sealed->Get(), 3, Protection::kRead, kSealWrite | kSealGrow);

  CHECK(write.has_value());
  CHECK(both.has_value());
}

void TestAMovedFromMappingIsEmpty() {
  auto made = MadeSealed(kPage);
  if (!made) {
    return;
  }

  const Mapping taken(std::move(made->mapping));

  CHECK(taken.Valid());
  CHECK(taken.Size() == kPage);
  CHECK(!made->mapping.Valid());
  CHECK(made->mapping.Size() == 0);
  CHECK(made->mapping.Data() == nullptr);
}

void TestADestroyedMappingIsUnmapped() {
  const std::byte *address = nullptr;
  {
    auto made = MakeSealed(kPage);
    CHECK(made.has_value());
    if (!made.has_value()) {
      return;
    }
    address = made->mapping.Data();
    CHECK(IsMapped(address, kPage));
  }
  CHECK(!IsMapped(address, kPage));
}

void TestAssigningAMappingUnmapsWhatItHeld() {
  auto sealed = MadePageAndTwo();
  if (!sealed) {
    return;
  }
  SealedBuffer &one = sealed->one;
  SealedBuffer &two = sealed->two;
  const std::byte *old_address = one.mapping.Data();

  one.mapping = std::move(two.mapping);

  CHECK(!IsMapped(old_address, kPage));
  CHECK(IsMapped(one.mapping.Data(), 2 * kPage));
  CHECK(one.mapping.Size() == 2 * kPage);
}

void TestAssigningAMappingEmptiesTheSource() {
  auto sealed = MadePageAndTwo();
  if (!sealed) {
    return;
  }
  SealedBuffer &one = sealed->one;
  SealedBuffer &two = sealed->two;

  one.mapping = std::move(two.mapping);

  CHECK(!two.mapping.Valid());
  CHECK(two.mapping.Size() == 0);
  CHECK(two.mapping.Data() == nullptr);
}

void TestAssigningAMappingToItselfKeepsIt() {
  auto made = MadeSealed(kPage);
  if (!made) {
    return;
  }
  Mapping *alias = &made->mapping;

  made->mapping = std::move(*alias);

  CHECK(made->mapping.Valid());
  CHECK(IsMapped(made->mapping.Data(), kPage));
}

void TestMapFileMapsTheWholeFileReadOnly() {
  const UniqueFd fd = Memfd(0, false);
  const std::string font = "font bytes";
  CHECK(::write(fd.Get(), font.data(), font.size()) ==
        static_cast<ssize_t>(font.size()));

  const auto mapped = MapFile(fd.Get());

  CHECK(mapped.has_value());
  if (mapped.has_value()) {
    CHECK(TextOf(*mapped) == font);
  }
}

void TestMapFileOfAnEmptyFileIsAnError() {
  const UniqueFd empty = Memfd(0, false);

  const auto mapped = MapFile(empty.Get());

  CHECK(!mapped.has_value());
}

void TestMapFileOfABadDescriptorIsEbadf() {
  const auto mapped = MapFile(-1);

  CHECK(!mapped.has_value());
  if (!mapped.has_value()) {
    CHECK(mapped.error() == EBADF);
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

int main() {
  TestMakeSealedGivesASealedMappedBuffer();
  TestWhatTheMakerWritesTheReceiverSees();
  TestASealedMemfdMapsExactlyTheBytesAsked();
  TestAnUnsealedMemfdIsRefused();
  TestAMemfdThatCannotBeSealedIsRefused();
  TestAShortMemfdIsRefused();
  TestAMapOfNoBytesIsRefused();
  TestAPipeAndABadDescriptorAreRefused();
  TestAMissingRequiredSealIsRefused();
  TestSealTextHoldsTheText();
  TestSealTextIsSealedAgainstEveryChange();
  TestNoHolderCanChangeSealedText();
  TestSealTextOfNothingIsAnEmptySealedMemfd();
  TestSealPiecesHoldsThePiecesInOrderUnderEverySeal();
  TestSealPiecesIsSealedAgainstEveryChange();
  TestSealPiecesOfNoPiecesIsAnEmptySealedMemfd();
  TestSealPiecesTakesPiecesLongerThanAPipe();
  TestRequiredSealsAreMetBySealText();
  TestAMovedFromMappingIsEmpty();
  TestADestroyedMappingIsUnmapped();
  TestAssigningAMappingUnmapsWhatItHeld();
  TestAssigningAMappingEmptiesTheSource();
  TestAssigningAMappingToItselfKeepsIt();
  TestMapFileMapsTheWholeFileReadOnly();
  TestMapFileOfAnEmptyFileIsAnError();
  TestMapFileOfABadDescriptorIsEbadf();
  return check_status();
}
