// Covers: display-core R6, R54
//
// The seat protocol: the layout of each message, every rejection of a
// request, and the refusal to encode a path that does not fit.
#include "shared/protocol.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "../../support/check.h"

// The values below are the spec's own: byte offsets and sizes, modes and
// flags.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::CloseRequest;
using solibre::display::DecodeReply;
using solibre::display::DecodeRequest;
using solibre::display::EncodeClose;
using solibre::display::EncodeOpen;
using solibre::display::EncodeReply;
using solibre::display::kOpenSize;
using solibre::display::OpenRequest;
using solibre::display::Received;
using solibre::display::Reply;
using solibre::display::ReplyStatus;

constexpr std::uint32_t kOpenKind = 1;
constexpr std::uint32_t kCloseKind = 2;
constexpr std::size_t kPathField = 256;

// The words of a message in native order, then the path field.
std::vector<std::byte> Message(std::uint32_t kind, std::uint32_t second,
                               std::string_view path = {},
                               std::size_t path_field = kPathField) {
  std::vector<std::byte> bytes(8 + path_field);
  std::ranges::copy(std::as_bytes(std::span(&kind, 1)), bytes.begin());
  std::ranges::copy(std::as_bytes(std::span(&second, 1)), bytes.begin() + 4);
  const std::size_t length = std::min(path.size(), path_field);
  std::ranges::copy(std::as_bytes(std::span(path)).first(length),
                    bytes.begin() + 8);
  return bytes;
}

std::uint32_t WordAt(std::span<const std::byte> bytes, std::size_t offset) {
  std::uint32_t word = 0;
  std::ranges::copy(bytes.subspan(offset, sizeof word),
                    std::as_writable_bytes(std::span(&word, 1)).begin());
  return word;
}

std::optional<OpenRequest> AsOpen(
    const std::optional<solibre::display::Request> &request) {
  if (request && std::holds_alternative<OpenRequest>(*request)) {
    return std::get<OpenRequest>(*request);
  }
  return std::nullopt;
}

std::optional<CloseRequest> AsClose(
    const std::optional<solibre::display::Request> &request) {
  if (request && std::holds_alternative<CloseRequest>(*request)) {
    return std::get<CloseRequest>(*request);
  }
  return std::nullopt;
}

std::string PathOf(const std::optional<solibre::display::Request> &request) {
  const auto open = AsOpen(request);
  return open ? open->path : std::string("not an open");
}

void ExpectHandle(const std::optional<solibre::display::Request> &request,
                  std::uint32_t handle) {
  const auto close = AsClose(request);
  CHECK(close.has_value());
  if (close) {
    CHECK(close->handle == handle);
  }
}

void ExpectReply(const std::optional<Reply> &reply, ReplyStatus status,
                 std::uint32_t value) {
  CHECK(reply.has_value());
  if (reply) {
    CHECK(reply->status == status);
    CHECK(reply->value == value);
  }
}

void ExpectOpen(const std::vector<std::byte> &bytes, std::uint32_t flags,
                const std::string &path) {
  const auto open = AsOpen(DecodeRequest(bytes, Received{}));
  CHECK(open.has_value());
  if (open) {
    CHECK(open->flags == flags);
    CHECK(open->path == path);
  }
}

void ExpectRejected(const std::vector<std::byte> &bytes,
                    Received received = {}) {
  CHECK(!DecodeRequest(bytes, received).has_value());
}

void TestDecodesAnOpen() {
  ExpectOpen(Message(kOpenKind, 0x802, "/virtual/devices/card0"), 0x802,
             "/virtual/devices/card0");
  ExpectOpen(Message(kOpenKind, 0, "x"), 0, "x");
}

void TestDecodesAPathOfEveryAllowedLength() {
  ExpectOpen(Message(kOpenKind, 0, std::string(255, 'a')), 0,
             std::string(255, 'a'));
}

void TestDecodesPathBytesOtherThanNul() {
  ExpectOpen(Message(kOpenKind, 1, "\xff\x01 \x7f"), 1, "\xff\x01 \x7f");
}

void TestDecodesAClose() {
  ExpectHandle(DecodeRequest(Message(kCloseKind, 7, {}, 0), {}), 7);
}

void TestRejectsATruncatedOrDescriptorCarryingMessage() {
  ExpectRejected(Message(kOpenKind, 0, "x"), Received{true, false});
  ExpectRejected(Message(kOpenKind, 0, "x"), Received{false, true});
  ExpectRejected(Message(kCloseKind, 1, {}, 0), Received{true, false});
  ExpectRejected(Message(kCloseKind, 1, {}, 0), Received{false, true});
}

void TestRejectsMessagesTooShortToHoldAKind() {
  ExpectRejected({});
  ExpectRejected(std::vector<std::byte>(3));
  ExpectRejected(std::vector<std::byte>(4));
}

void TestRejectsUnknownKinds() {
  ExpectRejected(Message(0, 0, "x"));
  ExpectRejected(Message(3, 0, {}, 0));
  ExpectRejected(Message(0xffffffffU, 0, "x"));
}

void TestRejectsAnOpenOfAnyOtherLength() {
  ExpectRejected(Message(kOpenKind, 0, "x", kPathField - 1));
  ExpectRejected(Message(kOpenKind, 0, "x", kPathField + 1));
  ExpectRejected(Message(kOpenKind, 0, "x", 0));
  ExpectRejected(Message(kOpenKind, 0, "x", 504));
}

void TestRejectsACloseOfAnyOtherLength() {
  ExpectRejected(Message(kCloseKind, 1, {}, 1));
  ExpectRejected(Message(kCloseKind, 1, {}, kPathField));
  ExpectRejected(std::vector<std::byte>(
      {std::byte{2}, std::byte{0}, std::byte{0}, std::byte{0}}));
}

void TestRejectsAnEmptyPath() { ExpectRejected(Message(kOpenKind, 0, {})); }

void TestRejectsAPathWithoutANul() {
  ExpectRejected(Message(kOpenKind, 0, std::string(256, 'a')));
}

void TestRejectsBytesAfterThePathsNul() {
  std::vector<std::byte> bytes = Message(kOpenKind, 0, "/dev/x");
  bytes[8 + 7] = std::byte{'y'};
  ExpectRejected(bytes);
  bytes = Message(kOpenKind, 0, "/dev/x");
  bytes.back() = std::byte{1};
  ExpectRejected(bytes);
}

void TestEncodesAnOpenInNativeOrder() {
  const auto open = EncodeOpen(0x802, "/virtual/devices/card0");
  CHECK(open.has_value());
  if (!open) {
    return;
  }
  CHECK(open->size() == kOpenSize);
  CHECK(WordAt(*open, 0) == kOpenKind);
  CHECK(WordAt(*open, 4) == 0x802);
  // The path, a NUL and zeros to the end of the field.
  const std::vector<std::byte> expected =
      Message(kOpenKind, 0x802, "/virtual/devices/card0");
  CHECK(std::vector<std::byte>(open->begin(), open->end()) == expected);
}

void TestEncodesTheLongestPath() {
  const std::string path(255, 'p');
  const auto open = EncodeOpen(0, path);
  CHECK(open.has_value());
  CHECK(open.has_value());
  if (open) {
    CHECK(PathOf(DecodeRequest(*open, {})) == path);
  }
}

void TestEncodeRefusesAPathThatDoesNotFit() {
  CHECK(!EncodeOpen(0, "").has_value());
  CHECK(!EncodeOpen(0, std::string(256, 'a')).has_value());
  CHECK(!EncodeOpen(0, std::string(4096, 'a')).has_value());
  CHECK(!EncodeOpen(0, std::string_view("a\0b", 3)).has_value());
  CHECK(!EncodeOpen(0, std::string_view("\0", 1)).has_value());
}

void TestEncodesAClose() {
  const auto close = EncodeClose(9);
  CHECK(close.size() == 8);
  CHECK(WordAt(close, 0) == kCloseKind);
  CHECK(WordAt(close, 4) == 9);
}

void TestEncodedRequestsDecodeToTheirInput() {
  const auto open = EncodeOpen(0x1234, "/a/b");
  CHECK(open.has_value());
  if (!open) {
    return;
  }
  ExpectOpen(std::vector<std::byte>(open->begin(), open->end()), 0x1234,
             "/a/b");
  ExpectHandle(DecodeRequest(EncodeClose(77), {}), 77);
}

void TestEncodesAReply() {
  const auto reply = EncodeReply(Reply{ReplyStatus::kError, 13});
  CHECK(reply.size() == 8);
  CHECK(WordAt(reply, 0) == 1);
  CHECK(WordAt(reply, 4) == 13);
  CHECK(WordAt(EncodeReply(Reply{ReplyStatus::kOk, 5}), 0) == 0);
}

void TestDecodesAReply() {
  ExpectReply(DecodeReply(EncodeReply(Reply{ReplyStatus::kOk, 5})),
              ReplyStatus::kOk, 5);
  ExpectReply(DecodeReply(EncodeReply(Reply{ReplyStatus::kError, 13})),
              ReplyStatus::kError, 13);
}

void TestDecodeReplyRejectsAnythingElse() {
  CHECK(!DecodeReply({}).has_value());
  CHECK(!DecodeReply(std::vector<std::byte>(7)).has_value());
  CHECK(!DecodeReply(std::vector<std::byte>(9)).has_value());
  CHECK(!DecodeReply(Message(2, 0, {}, 0)).has_value());
  CHECK(!DecodeReply(Message(0xffffffffU, 0, {}, 0)).has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestDecodesAnOpen();
  TestDecodesAPathOfEveryAllowedLength();
  TestDecodesPathBytesOtherThanNul();
  TestDecodesAClose();
  TestRejectsATruncatedOrDescriptorCarryingMessage();
  TestRejectsMessagesTooShortToHoldAKind();
  TestRejectsUnknownKinds();
  TestRejectsAnOpenOfAnyOtherLength();
  TestRejectsACloseOfAnyOtherLength();
  TestRejectsAnEmptyPath();
  TestRejectsAPathWithoutANul();
  TestRejectsBytesAfterThePathsNul();
  TestEncodesAnOpenInNativeOrder();
  TestEncodesTheLongestPath();
  TestEncodeRefusesAPathThatDoesNotFit();
  TestEncodesAClose();
  TestEncodedRequestsDecodeToTheirInput();
  TestEncodesAReply();
  TestDecodesAReply();
  TestDecodeReplyRejectsAnythingElse();
  return check_status();
}
