// Covers: text-editor R12
//
// A text area's text in sealed memory: a text sealed against writing and
// mapped as it is, and a worker's memfd mapped for reading when it holds the
// seals and the bytes it says.
#include "sys/memfd_text.h"

#include <fcntl.h>
#include <unistd.h>

#include <cstdint>
#include <memory>
#include <string_view>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "core/ports.h"
#include "kit/unique_fd.h"
#include "protocol/app.h"
#include "shared/sealed.h"
#include "solibre/toolkit/error.h"

// The sizes are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner,cppcoreguidelines-pro-type-vararg)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::detail::MemfdText;

// A copy of the descriptor, as a worker's message holds one.
app::Memfd Received(int fd, std::uint64_t bytes) {
  app::Memfd memfd;
  memfd.fd = solibre::kit::UniqueFd(::dup(fd));
  memfd.bytes = bytes;
  return memfd;
}

void TestATextIsSealedAgainstWritingAndMappedAsItIs() {
  MemfdText memory;
  const auto sealed = memory.Seal("one\ntwo");

  Expect(sealed.has_value());
  if (!sealed) {
    return;
  }
  Expect(sealed->mapped.bytes == "one\ntwo");
  Expect(sealed->memory != nullptr);
  const int seals = ::fcntl(sealed->memory->Descriptor(), F_GET_SEALS);
  Expect((seals & F_SEAL_WRITE) != 0);
  Expect((seals & F_SEAL_SHRINK) != 0 && (seals & F_SEAL_GROW) != 0);
}

void TestAnEmptyTextHoldsNoMemory() {
  MemfdText memory;
  const auto sealed = memory.Seal("");

  Expect(sealed.has_value());
  Expect(sealed->memory == nullptr);
  Expect(sealed->mapped.bytes.empty());
}

void TestAWorkersSealedMemfdIsMappedForReading() {
  MemfdText memory;
  const auto sealed = memory.Seal("héllo");
  Expect(sealed.has_value());
  if (!sealed) {
    return;
  }

  const auto mapped = memory.Map(
      Received(sealed->memory->Descriptor(), sealed->mapped.bytes.size()));

  Expect(mapped.has_value());
  if (!mapped) {
    return;
  }
  Expect(mapped->bytes == "héllo");
  Expect(mapped->keeper != nullptr);
}

void TestTheMappingOutlivesTheDescriptorAndTheSealedText() {
  MemfdText memory;
  std::shared_ptr<const void> keeper;
  std::string_view bytes;
  {
    const auto sealed = memory.Seal("still here");
    Expect(sealed.has_value());
    keeper = sealed->mapped.keeper;
    bytes = sealed->mapped.bytes;
  }

  Expect(bytes == "still here");
}

void TestNothingIsMappedForNoBytes() {
  MemfdText memory;
  const auto mapped = memory.Map(app::Memfd{});

  Expect(mapped.has_value());
  Expect(mapped->bytes.empty());
}

void TestAMemfdThatIsNotSealedAgainstWritingIsRefused() {
  MemfdText memory;
  auto open = solibre::display::MakeSealed(8);
  Expect(open.has_value());
  if (!open) {
    return;
  }

  const auto mapped = memory.Map(Received(open->fd.Get(), 8));

  Expect(!mapped.has_value() && mapped.error() == Error::kNoMemory);
}

void TestAMemfdShorterThanItsByteCountIsRefused() {
  MemfdText memory;
  const auto sealed = memory.Seal("short");
  Expect(sealed.has_value());
  if (!sealed) {
    return;
  }

  const auto mapped = memory.Map(Received(sealed->memory->Descriptor(), 6));

  Expect(!mapped.has_value() && mapped.error() == Error::kNoMemory);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner,cppcoreguidelines-pro-type-vararg)

int main() {
  TestATextIsSealedAgainstWritingAndMappedAsItIs();
  TestAnEmptyTextHoldsNoMemory();
  TestAWorkersSealedMemfdIsMappedForReading();
  TestTheMappingOutlivesTheDescriptorAndTheSealedText();
  TestNothingIsMappedForNoBytes();
  TestAMemfdThatIsNotSealedAgainstWritingIsRefused();
  TestAMemfdShorterThanItsByteCountIsRefused();
  return check_status();
}
