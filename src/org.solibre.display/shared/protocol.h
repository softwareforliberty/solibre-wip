// The seat protocol between the display core and the seat helper: the byte
// layout of the three messages and their encoders and decoders. Pure; in
// native byte order, as both programs run on one machine and come from one
// bundle (the design's Alternatives).
#ifndef SOLIBRE_DISPLAY_SHARED_PROTOCOL_H_
#define SOLIBRE_DISPLAY_SHARED_PROTOCOL_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>

namespace solibre::display {

/// The most bytes a request may have; a longer message is truncated.
inline constexpr std::size_t kMaxRequestSize = 512;
/// The path field of an `open`, and the longest path it holds.
inline constexpr std::size_t kPathFieldSize = 256;
inline constexpr std::size_t kMaxPathLength = kPathFieldSize - 1;
inline constexpr std::size_t kOpenSize = 8 + kPathFieldSize;
inline constexpr std::size_t kCloseSize = 8;
inline constexpr std::size_t kReplySize = 8;

struct OpenRequest {
  std::uint32_t flags = 0;
  std::string path;
};

struct CloseRequest {
  std::uint32_t handle = 0;
};

using Request = std::variant<OpenRequest, CloseRequest>;

/// What the receiver knows of a message besides its bytes.
struct Received {
  bool truncated = false;     // The message was longer than the buffer.
  bool control_data = false;  // It carried descriptors or other control data.
};

enum class ReplyStatus : std::uint32_t { kOk = 0, kError = 1 };

/// `kOk` with a handle (to an `open`) or 0 (to a `close`), or `kError` with
/// an errno.
struct Reply {
  ReplyStatus status = ReplyStatus::kOk;
  std::uint32_t value = 0;
};

/// Turns any bytes into one request, or nothing: a message that is not
/// exactly an `open` or a `close`, that was truncated, or that carried
/// control data is rejected.
std::optional<Request> DecodeRequest(std::span<const std::byte> bytes,
                                     Received received);

/// An `open` for a path of 1 to 255 bytes with no NUL; nothing for any other
/// path. It never truncates.
std::optional<std::array<std::byte, kOpenSize>> EncodeOpen(
    std::uint32_t flags, std::string_view path);

std::array<std::byte, kCloseSize> EncodeClose(std::uint32_t handle);

std::array<std::byte, kReplySize> EncodeReply(Reply reply);

/// A reply, or nothing for bytes that are not exactly one.
std::optional<Reply> DecodeReply(std::span<const std::byte> bytes);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SHARED_PROTOCOL_H_
