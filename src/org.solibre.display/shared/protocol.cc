#include "protocol.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace solibre::display {

namespace {

constexpr std::uint32_t kOpenKind = 1;
constexpr std::uint32_t kCloseKind = 2;
constexpr std::size_t kWordSize = sizeof(std::uint32_t);
constexpr std::size_t kPathOffset = 2 * kWordSize;

void PutWord(std::span<std::byte> bytes, std::size_t offset,
             std::uint32_t word) {
  const auto raw = std::bit_cast<std::array<std::byte, kWordSize>>(word);
  std::ranges::copy(raw, bytes.begin() + static_cast<std::ptrdiff_t>(offset));
}

std::uint32_t WordAt(std::span<const std::byte> bytes, std::size_t offset) {
  std::array<std::byte, kWordSize> raw{};
  std::ranges::copy(bytes.subspan(offset, kWordSize), raw.begin());
  return std::bit_cast<std::uint32_t>(raw);
}

// The path field: a path of 1 to 255 bytes, a NUL, and zeros to the end.
std::optional<std::string> DecodePath(std::span<const std::byte> field) {
  const auto nul = std::ranges::find(field, std::byte{0});
  if (nul == field.begin() || nul == field.end()) {
    return std::nullopt;
  }
  const bool zeros_after = std::all_of(
      nul, field.end(), [](std::byte byte) { return byte == std::byte{0}; });
  if (!zeros_after) {
    return std::nullopt;
  }
  std::string path(static_cast<std::size_t>(nul - field.begin()), '\0');
  std::ranges::transform(
      field.first(path.size()), path.begin(),
      [](std::byte byte) { return static_cast<char>(byte); });
  return path;
}

}  // namespace

std::optional<Request> DecodeRequest(std::span<const std::byte> bytes,
                                     Received received) {
  if (received.truncated || received.control_data || bytes.size() < kWordSize) {
    return std::nullopt;
  }
  const std::uint32_t kind = WordAt(bytes, 0);
  if (kind == kCloseKind && bytes.size() == kCloseSize) {
    return CloseRequest{WordAt(bytes, kWordSize)};
  }
  if (kind != kOpenKind || bytes.size() != kOpenSize) {
    return std::nullopt;
  }
  std::optional<std::string> path = DecodePath(bytes.subspan(kPathOffset));
  if (!path) {
    return std::nullopt;
  }
  return OpenRequest{WordAt(bytes, kWordSize), std::move(*path)};
}

std::optional<std::array<std::byte, kOpenSize>> EncodeOpen(
    std::uint32_t flags, std::string_view path) {
  if (path.empty() || path.size() > kMaxPathLength ||
      path.find('\0') != std::string_view::npos) {
    return std::nullopt;
  }
  std::array<std::byte, kOpenSize> bytes{};
  PutWord(bytes, 0, kOpenKind);
  PutWord(bytes, kWordSize, flags);
  std::ranges::copy(std::as_bytes(std::span(path)),
                    bytes.begin() + static_cast<std::ptrdiff_t>(kPathOffset));
  return bytes;
}

std::array<std::byte, kCloseSize> EncodeClose(std::uint32_t handle) {
  std::array<std::byte, kCloseSize> bytes{};
  PutWord(bytes, 0, kCloseKind);
  PutWord(bytes, kWordSize, handle);
  return bytes;
}

std::array<std::byte, kReplySize> EncodeReply(Reply reply) {
  std::array<std::byte, kReplySize> bytes{};
  PutWord(bytes, 0, static_cast<std::uint32_t>(reply.status));
  PutWord(bytes, kWordSize, reply.value);
  return bytes;
}

std::optional<Reply> DecodeReply(std::span<const std::byte> bytes) {
  if (bytes.size() != kReplySize) {
    return std::nullopt;
  }
  const std::uint32_t status = WordAt(bytes, 0);
  if (status != static_cast<std::uint32_t>(ReplyStatus::kOk) &&
      status != static_cast<std::uint32_t>(ReplyStatus::kError)) {
    return std::nullopt;
  }
  return Reply{static_cast<ReplyStatus>(status), WordAt(bytes, kWordSize)};
}

}  // namespace solibre::display
