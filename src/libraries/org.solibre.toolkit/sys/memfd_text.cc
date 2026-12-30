#include "memfd_text.h"

#include <cstddef>
#include <expected>
#include <memory>
#include <string_view>
#include <utility>

#include <solibre/toolkit/error.h>

#include "core/ports.h"
#include "memfd_sealer.h"
#include "protocol/app.h"
#include "shared/sealed.h"

namespace solibre::toolkit::detail {
namespace {

// A mapping as the text's view of it, kept alive by `keeper`.
MappedText ViewOf(display::Mapping mapping) {
  const std::string_view bytes(
      // The mapping's bytes are the text's.
      // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
      reinterpret_cast<const char *>(mapping.Data()), mapping.Size());
  return MappedText{
      .keeper = std::make_shared<const display::Mapping>(std::move(mapping)),
      .bytes = bytes};
}

}  // namespace

std::expected<SealedText, Error> MemfdText::Seal(std::string_view text) {
  if (text.empty()) {
    return SealedText{};
  }
  auto descriptor = display::SealText(text);
  if (!descriptor) {
    return std::unexpected(Error::kNoMemory);
  }
  auto mapping =
      display::MapSealed(descriptor->Get(), text.size(),
                         display::Protection::kRead, display::kSealWrite);
  if (!mapping) {
    return std::unexpected(Error::kNoMemory);
  }
  return SealedText{
      .memory = std::make_shared<const SealedMemfd>(*std::move(descriptor)),
      .mapped = ViewOf(*std::move(mapping))};
}

std::expected<MappedText, Error> MemfdText::Map(
    const display::protocol::app::Memfd &memfd) {
  if (memfd.bytes == 0) {
    return MappedText{};
  }
  auto mapping =
      display::MapSealed(memfd.fd.Get(), static_cast<std::size_t>(memfd.bytes),
                         display::Protection::kRead, display::kSealWrite);
  if (!mapping) {
    return std::unexpected(Error::kNoMemory);
  }
  return ViewOf(*std::move(mapping));
}

}  // namespace solibre::toolkit::detail
