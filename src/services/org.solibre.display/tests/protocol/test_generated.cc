// Covers: scene-workers R4, R5, R7
// Covers: toolkit-demo R8
//
// The generated codecs over
// src/services/org.solibre.display/tests/protocol/all-types.kdl, which has
// every field type: each rejection of R4 and refusal of R7, the order the
// decoder checks in, the descriptors a rejection closes, the agreement of R5,
// and the encodings the wire format gives.
#include "protocol/all_types.h"

#include <poll.h>
#include <unistd.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "kit/unique_fd.h"
#include "shared/transport.h"

// The values below are test data: byte values, counts and the range limits of
// the schema.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

namespace proto = solibre::display::protocol::all_types;
using solibre::display::DecodeError;
using solibre::display::Incoming;
using solibre::kit::UniqueFd;
using solibre::testing::Expect;
using Bytes = std::vector<std::byte>;

Bytes Raw(std::initializer_list<int> values) {
  Bytes bytes;
  for (const int value : values) {
    bytes.push_back(static_cast<std::byte>(value));
  }
  return bytes;
}

// A `scalars` packet that is valid, with `ranged`, `mode` and `signed`
// replaceable.
Bytes Scalars(int ranged = 5, int mode = 3, std::int32_t signed_value = -2) {
  const auto bits = static_cast<std::uint32_t>(signed_value);
  return Raw({1,
              7,
              ranged,
              0,
              1,
              0,
              0,
              0,
              static_cast<int>(bits & 0xFFU),
              static_cast<int>((bits >> 8) & 0xFFU),
              static_cast<int>((bits >> 16) & 0xFFU),
              static_cast<int>(bits >> 24),
              1,
              2,
              3,
              4,
              5,
              6,
              7,
              8,
              1,
              mode});
}

// A `texts` packet: the name, then each rect as its `x` and its label.
Bytes Texts(const std::string &name, const Bytes &rects_tail, int count) {
  Bytes bytes = Raw({2, static_cast<int>(name.size()), 0});
  for (const char c : name) {
    bytes.push_back(static_cast<std::byte>(c));
  }
  bytes.push_back(static_cast<std::byte>(count));
  bytes.push_back(std::byte{0});
  bytes.insert(bytes.end(), rects_tail.begin(), rects_tail.end());
  return bytes;
}

// One rect: `x` 0 and the label "a".
Bytes OneRect() { return Raw({0, 0, 0, 0, 1, 0, 'a'}); }

UniqueFd Pipe(UniqueFd *write_end) {
  std::array<int, 2> fds{};
  CHECK(::pipe(fds.data()) == 0);
  write_end->Reset(fds[1]);
  return UniqueFd(fds[0]);
}

// Whether the read end of a pipe is closed: its write end then polls an error.
bool ReaderIsClosed(const UniqueFd &write_end) {
  pollfd poll_fd{.fd = write_end.Get(), .events = POLLOUT, .revents = 0};
  CHECK(::poll(&poll_fd, 1, 0) == 1);
  return (poll_fd.revents & POLLERR) != 0;
}

Incoming Packet(Bytes bytes) {
  Incoming incoming;
  incoming.bytes = std::move(bytes);
  return incoming;
}

// The message of type T a decode gave, or null with a failed check.
template <typename T, typename Variant>
const T *Get(const std::expected<Variant, DecodeError> &decoded) {
  CHECK(decoded.has_value());
  if (!decoded.has_value()) {
    return nullptr;
  }
  const T *message = std::get_if<T>(&*decoded);
  CHECK(message != nullptr);
  return message;
}

std::string Problem(const std::expected<proto::FromLeft, DecodeError> &result) {
  CHECK(!result.has_value());
  return result.has_value() ? std::string() : result.error().problem;
}

std::string ProblemRight(
    const std::expected<proto::FromRight, DecodeError> &result) {
  CHECK(!result.has_value());
  return result.has_value() ? std::string() : result.error().problem;
}

bool Accepted(Bytes bytes) {
  return proto::DecodeFromLeft(Packet(std::move(bytes))).has_value();
}

std::string Rejected(Bytes bytes) {
  return Problem(proto::DecodeFromLeft(Packet(std::move(bytes))));
}

void TestAHelloEncodesToItsFields() {
  const auto sent =
      proto::Encode(proto::Hello{.min_version = 2, .max_version = 4});

  CHECK(sent.has_value());
  if (sent.has_value()) {
    CHECK(sent->bytes == Raw({0, 2, 0, 4, 0}));
    CHECK(sent->fds.empty());
  }
}

void TestAHelloDecodes() {
  const auto decoded = proto::DecodeFromLeft(Packet(Raw({0, 2, 0, 4, 0})));

  const auto *hello = Get<proto::Hello>(decoded);

  CHECK(hello != nullptr);
  if (hello != nullptr) {
    CHECK(hello->min_version == 2);
    CHECK(hello->max_version == 4);
  }
}

void TestEitherSideMaySendHello() {
  CHECK(proto::DecodeFromLeft(Packet(Raw({0, 1, 0, 1, 0}))).has_value());
  CHECK(proto::DecodeFromRight(Packet(Raw({0, 1, 0, 1, 0}))).has_value());
}

void TestEveryScalarDecodesInLittleEndian() {
  const auto decoded = proto::DecodeFromLeft(Packet(Scalars()));

  const auto *scalars = Get<proto::Scalars>(decoded);

  if (scalars == nullptr) {
    return;
  }
  CHECK(scalars->small == 7);
  CHECK(scalars->ranged == 5);
  CHECK(scalars->wide == 1);
  CHECK(scalars->signed_ == -2);
  CHECK(scalars->huge == 0x0807060504030201ULL);
  CHECK(scalars->flag);
  CHECK(scalars->mode == proto::Mode::kOnState);
}

void TestTextsAndListsDecode() {
  const auto decoded = proto::DecodeFromLeft(Packet(Texts("ab", OneRect(), 1)));

  const auto *texts = Get<proto::Texts>(decoded);

  if (texts == nullptr) {
    return;
  }
  CHECK(texts->name == "ab");
  CHECK(texts->rects.size() == 1);
  if (texts->rects.size() == 1) {
    CHECK(texts->rects[0].label == "a");
  }
}

// A `files` packet, with the read ends of two pipes, whose write ends are set.
Incoming FilesPacket(UniqueFd *first_write, UniqueFd *second_write) {
  Incoming incoming = Packet(Raw({3, 9, 0, 0, 0, 0, 0, 0, 0}));
  incoming.fds.push_back(Pipe(first_write));
  incoming.fds.push_back(Pipe(second_write));
  return incoming;
}

void TestAMessageWithDescriptorsOwnsThemInFieldOrder() {
  UniqueFd first_write;
  UniqueFd second_write;
  Incoming incoming = FilesPacket(&first_write, &second_write);
  const int first = incoming.fds[0].Get();
  const int second = incoming.fds[1].Get();

  const auto decoded = proto::DecodeFromRight(std::move(incoming));

  const auto *files = Get<proto::Files>(decoded);
  if (files == nullptr) {
    return;
  }
  CHECK(files->plain.Get() == first);
  CHECK(files->pages.fd.Get() == second);
  CHECK(files->pages.bytes == 9);
  CHECK(!ReaderIsClosed(first_write));
}

void TestAMessageWithNoFieldsDecodes() {
  CHECK(proto::DecodeFromRight(Packet(Raw({4}))).has_value());
}

void TestAnUnknownIdIsRejected() {
  CHECK(Rejected(Raw({77})) == "unknown message id");
}

void TestAnIdTheOtherSideSendsIsRejected() {
  CHECK(ProblemRight(proto::DecodeFromRight(Packet(Scalars()))) ==
        "message scalars is not sent by right");
  CHECK(Problem(proto::DecodeFromLeft(Packet(Raw({4})))) ==
        "message empty is not sent by left");
}

void TestAnEmptyPacketIsRejected() { CHECK(Rejected({}) == "empty message"); }

void TestATruncatedPacketIsRejected() {
  Incoming incoming = Packet(Scalars());
  incoming.truncated = true;

  CHECK(Problem(proto::DecodeFromLeft(std::move(incoming))) ==
        "message was truncated");
}

void TestOtherControlDataIsRejected() {
  Incoming incoming = Packet(Scalars());
  incoming.other_control = true;

  CHECK(Problem(proto::DecodeFromLeft(std::move(incoming))) ==
        "message carried control data other than descriptors");
}

void TestALengthThatIsNotTheFieldsIsRejected() {
  Bytes shorter = Scalars();
  shorter.pop_back();
  Bytes longer = Scalars();
  longer.push_back(std::byte{0});

  CHECK(Rejected(std::move(shorter)) ==
        "message length does not match its fields");
  CHECK(Rejected(std::move(longer)) ==
        "message length does not match its fields");
  CHECK(Rejected(Raw({1})) == "message length does not match its fields");
}

void TestAnIntegerOutsideItsRangeIsRejected() {
  CHECK(Rejected(Scalars(1)) == "scalars: ranged out of range");
  CHECK(Rejected(Scalars(10)) == "scalars: ranged out of range");
  CHECK(Accepted(Scalars(2)));
  CHECK(Accepted(Scalars(9)));
}

void TestAnEnumOutsideItsValuesIsRejected() {
  CHECK(Rejected(Scalars(5, 5)) == "scalars: mode out of range");
  CHECK(Accepted(Scalars(5, 4)));
}

void TestABoolThatIsNotZeroOrOneIsRejected() {
  Bytes bytes = Scalars();
  bytes[bytes.size() - 2] = std::byte{2};

  CHECK(Rejected(std::move(bytes)) == "scalars: flag out of range");
}

void TestASignedIntegerOutsideItsRangeIsRejected() {
  CHECK(Accepted(Scalars(5, 3, -3)));
  CHECK(Accepted(Scalars(5, 3, 3)));
  CHECK(Rejected(Scalars(5, 3, -4)) == "scalars: signed out of range");
  CHECK(Rejected(Scalars(5, 3, 4)) == "scalars: signed out of range");
}

void TestAStringOutsideItsLengthsIsRejected() {
  CHECK(Rejected(Texts("", OneRect(), 1)) == "texts: name out of range");
  CHECK(Rejected(Texts("123456789", OneRect(), 1)) ==
        "texts: name out of range");
  CHECK(Accepted(Texts("12345678", OneRect(), 1)));
}

void TestAStringWithANulIsRejected() {
  CHECK(Rejected(Texts(std::string("a\0b", 3), OneRect(), 1)) ==
        "texts: name is not UTF-8 or holds a NUL");
}

void TestAStringThatIsNotUtf8IsRejected() {
  // Overlong forms, surrogates, a character past U+10FFFF, bad leads, a
  // missing continuation and a sequence cut short.
  const std::vector<std::string> bad = {"\xC0\x80",
                                        "\xE0\x80\x80",
                                        "\xF0\x80\x80\x80",
                                        "\xED\xA0\x80",
                                        "\xED\xBF\xBF",
                                        "\xE0\x9F\xBF",
                                        "\xF0\x8F\xBF\xBF",
                                        "\xF4\x90\x80\x80",
                                        "\xF5\x80\x80\x80",
                                        "\xF8\x88\x80\x80\x80",
                                        "\x80",
                                        "\xC3(",
                                        "\xE2\x82",
                                        "\xC3"};
  for (const std::string &text : bad) {
    CHECK(Rejected(Texts(text, OneRect(), 1)) ==
          "texts: name is not UTF-8 or holds a NUL");
  }
  const std::vector<std::string> good = {
      "\xC3\xA9",     "\xE2\x82\xAC",     "\xF0\x9F\x98\x80", "\xED\x9F\xBF",
      "\xEE\x80\x80", "\xF4\x8F\xBF\xBF", "\xC2\x80",         "\x7F"};
  for (const std::string &text : good) {
    CHECK(Accepted(Texts(text, OneRect(), 1)));
  }
}

void TestAListOutsideItsCountsIsRejected() {
  CHECK(Rejected(Texts("a", {}, 0)) == "texts: rects out of range");
  CHECK(Rejected(Texts("a", {}, 4)) == "texts: rects out of range");
}

void TestAListElementIsCheckedLikeAField() {
  CHECK(Rejected(Texts("a", Raw({0, 0, 0, 0, 5, 0, 'a', 'b', 'c', 'd', 'e'}),
                       1)) == "rect: label out of range");
  CHECK(Rejected(Texts("a", Raw({10, 0, 0, 0, 0, 0}), 1)) ==
        "rect: x out of range");
}

void TestAMemfdSizeOutsideItsRangeIsRejected() {
  for (const int stated : {1, 101}) {
    Incoming incoming = Packet(Raw({3, stated, 0, 0, 0, 0, 0, 0, 0}));
    UniqueFd first_write;
    UniqueFd second_write;
    incoming.fds.push_back(Pipe(&first_write));
    incoming.fds.push_back(Pipe(&second_write));

    CHECK(ProblemRight(proto::DecodeFromRight(std::move(incoming))) ==
          "files: pages out of range");
    CHECK(ReaderIsClosed(first_write));
    CHECK(ReaderIsClosed(second_write));
  }
}

void TestTheWrongNumberOfDescriptorsIsRejected() {
  UniqueFd write_end;
  Incoming one = Packet(Raw({3, 9, 0, 0, 0, 0, 0, 0, 0}));
  one.fds.push_back(Pipe(&write_end));
  Incoming none = Packet(Raw({3, 9, 0, 0, 0, 0, 0, 0, 0}));
  Incoming extra = Packet(Raw({4}));
  UniqueFd extra_write;
  extra.fds.push_back(Pipe(&extra_write));

  CHECK(ProblemRight(proto::DecodeFromRight(std::move(one))) ==
        "files: wrong number of descriptors");
  CHECK(ReaderIsClosed(write_end));
  CHECK(ProblemRight(proto::DecodeFromRight(std::move(none))) ==
        "files: wrong number of descriptors");
  CHECK(ProblemRight(proto::DecodeFromRight(std::move(extra))) ==
        "empty: wrong number of descriptors");
  CHECK(ReaderIsClosed(extra_write));
}

void TestEveryRejectionClosesTheDescriptors() {
  // An empty packet, an unknown id, another side's message and a short one.
  const std::vector<Bytes> cases = {Raw({}), Raw({77}), Scalars(), Raw({3, 9})};
  for (const Bytes &bytes : cases) {
    UniqueFd write_end;
    Incoming incoming = Packet(bytes);
    incoming.fds.push_back(Pipe(&write_end));

    CHECK(!proto::DecodeFromRight(std::move(incoming)).has_value());
    CHECK(ReaderIsClosed(write_end));
  }
  UniqueFd truncated_write;
  Incoming truncated = Packet(Raw({3, 9, 0, 0, 0, 0, 0, 0, 0}));
  truncated.truncated = true;
  truncated.fds.push_back(Pipe(&truncated_write));
  CHECK(!proto::DecodeFromRight(std::move(truncated)).has_value());
  CHECK(ReaderIsClosed(truncated_write));
}

void TestTheChecksRunInAFixedOrder() {
  // Truncation beats the other control data, which beats an empty packet,
  // an unknown id, the sender, the fields, the length and the descriptors.
  Incoming both = Packet({});
  both.truncated = true;
  both.other_control = true;
  CHECK(Problem(proto::DecodeFromLeft(std::move(both))) ==
        "message was truncated");
  Incoming control = Packet({});
  control.other_control = true;
  CHECK(Problem(proto::DecodeFromLeft(std::move(control))) ==
        "message carried control data other than descriptors");
  CHECK(Rejected(Raw({77, 1, 2})) == "unknown message id");
  CHECK(ProblemRight(proto::DecodeFromRight(Packet(Raw({1, 0})))) ==
        "message scalars is not sent by right");
  CHECK(Rejected(Scalars(1)) == "scalars: ranged out of range");
  Bytes long_and_out_of_range = Scalars(1);
  long_and_out_of_range.push_back(std::byte{0});
  CHECK(Rejected(std::move(long_and_out_of_range)) ==
        "scalars: ranged out of range");
  UniqueFd write_end;
  Incoming extra = Packet(Scalars(1));
  extra.fds.push_back(Pipe(&write_end));
  CHECK(Problem(proto::DecodeFromLeft(std::move(extra))) ==
        "scalars: ranged out of range");
}

void TestPeekIdNamesKnownIds() {
  const Bytes none;
  CHECK(!proto::PeekId(none).has_value());
  CHECK(!proto::PeekId(Raw({77})).has_value());
  CHECK(proto::PeekId(Raw({0})) == proto::MessageId::kHello);
  CHECK(proto::PeekId(Raw({1, 9, 9})) == proto::MessageId::kScalars);
  CHECK(proto::PeekId(Raw({4})) == proto::MessageId::kEmpty);
  CHECK(proto::PeekId(Raw({5})) == proto::MessageId::kFramed);
  CHECK(proto::PeekId(Raw({7})) == proto::MessageId::kHugeFile);
  CHECK(!proto::PeekId(Raw({8})).has_value());
}

void TestAgreeGivesTheVersionBothSpeak() {
  CHECK(proto::Agree(proto::Hello{1, 3}) == 3);
  CHECK(proto::Agree(proto::Hello{3, 3}) == 3);
  CHECK(proto::Agree(proto::Hello{3, 9}) == 3);
  CHECK(proto::Agree(proto::Hello{0, 65535}) == 3);
  CHECK(!proto::Agree(proto::Hello{4, 9}).has_value());
  CHECK(!proto::Agree(proto::Hello{0, 2}).has_value());
}

void TestTheLimitsAreTheSchemas() {
  CHECK(proto::kMinVersion == 3);
  CHECK(proto::kMaxVersion == 3);
  CHECK(proto::kMaxSize == 1024);
}

proto::Scalars GoodScalars() {
  proto::Scalars scalars;
  scalars.small = 7;
  scalars.ranged = 5;
  scalars.wide = 1;
  scalars.signed_ = -2;
  scalars.huge = 0x0807060504030201ULL;
  scalars.flag = true;
  scalars.mode = proto::Mode::kOnState;
  return scalars;
}

void TestAnEncodedMessageDecodesToItself() {
  const auto sent = proto::Encode(GoodScalars());
  CHECK(sent.has_value());
  if (!sent.has_value()) {
    return;
  }
  CHECK(sent->bytes == Scalars());
}

void TestAnEncoderRefusesWhatTheDecoderRejects() {
  proto::Scalars low = GoodScalars();
  low.ranged = 1;
  proto::Scalars high = GoodScalars();
  high.ranged = 10;
  proto::Scalars signed_low = GoodScalars();
  signed_low.signed_ = -4;
  proto::Scalars bad_mode = GoodScalars();
  // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange)
  bad_mode.mode = static_cast<proto::Mode>(5);

  CHECK(!proto::Encode(low).has_value());
  CHECK(!proto::Encode(high).has_value());
  CHECK(!proto::Encode(signed_low).has_value());
  CHECK(!proto::Encode(bad_mode).has_value());
  const auto refused = proto::Encode(low);
  if (!refused.has_value()) {
    CHECK(refused.error().problem == "scalars: ranged out of range");
  }
}

void TestAnEncoderRefusesBadTextsAndLists() {
  proto::Texts texts;
  texts.name = "ab";
  texts.rects.push_back(proto::Rect{.x = 0, .label = "a"});
  CHECK(proto::Encode(texts).has_value());

  proto::Texts empty_name = texts;
  empty_name.name.clear();
  proto::Texts long_name = texts;
  long_name.name = "123456789";
  proto::Texts nul = texts;
  nul.name = std::string("a\0", 2);
  proto::Texts not_utf8 = texts;
  not_utf8.name = "\xC0\x80";
  proto::Texts no_rects = texts;
  no_rects.rects.clear();
  proto::Texts many_rects = texts;
  many_rects.rects.assign(4, proto::Rect{.x = 0, .label = "a"});
  proto::Texts bad_element = texts;
  bad_element.rects[0].x = 10;
  proto::Texts bad_label = texts;
  bad_label.rects[0].label = "abcde";

  for (const proto::Texts *bad :
       {&empty_name, &long_name, &nul, &not_utf8, &no_rects, &many_rects,
        &bad_element, &bad_label}) {
    CHECK(!proto::Encode(*bad).has_value());
  }
}

void TestAnEncodedListDecodesBack() {
  proto::Texts texts;
  texts.name = "ab";
  texts.rects.push_back(proto::Rect{.x = -5, .label = "wxyz"});
  texts.rects.push_back(proto::Rect{.x = 9, .label = ""});
  const auto sent = proto::Encode(texts);
  CHECK(sent.has_value());
  if (!sent.has_value()) {
    return;
  }

  const auto decoded = proto::DecodeFromLeft(Packet(sent->bytes));

  const auto *back = Get<proto::Texts>(decoded);
  if (back == nullptr) {
    return;
  }
  CHECK(back->rects.size() == 2);
  if (back->rects.size() != 2) {
    return;
  }
  CHECK(back->name == "ab");
  CHECK(back->rects[0].x == -5);
  CHECK(back->rects[0].label == "wxyz");
  CHECK(back->rects[1].x == 9);
}

void TestAMessageWithNothingEncodesToItsId() {
  const auto sent = proto::Encode(proto::Empty{});

  CHECK(sent.has_value());
  if (sent.has_value()) {
    CHECK(sent->bytes == Raw({4}));
  }
}

void TestAnOutgoingMessageBorrowsItsDescriptors() {
  UniqueFd plain_write;
  UniqueFd pages_write;
  const UniqueFd plain = Pipe(&plain_write);
  const UniqueFd pages = Pipe(&pages_write);
  const proto::FilesOut files{.plain = plain.Get(),
                              .pages = {.fd = pages.Get(), .bytes = 9}};

  const auto sent = proto::Encode(files);

  CHECK(sent.has_value());
  if (!sent.has_value()) {
    return;
  }
  CHECK(sent->bytes == Raw({3, 9, 0, 0, 0, 0, 0, 0, 0}));
  CHECK(sent->fds == (std::vector<int>{plain.Get(), pages.Get()}));
  CHECK(!ReaderIsClosed(plain_write));
}

void TestAnOutgoingMessageIsRefusedForABadDescriptorOrSize() {
  UniqueFd write_end;
  const UniqueFd good = Pipe(&write_end);

  CHECK(!proto::Encode(proto::FilesOut{-1, {good.Get(), 9}}).has_value());
  CHECK(!proto::Encode(proto::FilesOut{good.Get(), {-1, 9}}).has_value());
  CHECK(
      !proto::Encode(proto::FilesOut{good.Get(), {good.Get(), 1}}).has_value());
  CHECK(!proto::Encode(proto::FilesOut{good.Get(), {good.Get(), 101}})
             .has_value());
  CHECK(proto::Encode(proto::FilesOut{good.Get(), {good.Get(), 100}})
            .has_value());
  CHECK(
      proto::Encode(proto::FilesOut{good.Get(), {good.Get(), 2}}).has_value());
}

void TestBorrowEncodesAsTheDecodedMessage() {
  UniqueFd first_write;
  UniqueFd second_write;
  Incoming incoming = FilesPacket(&first_write, &second_write);
  auto decoded = proto::DecodeFromRight(std::move(incoming));
  CHECK(decoded.has_value());
  if (!decoded.has_value()) {
    return;
  }
  const auto *files = std::get_if<proto::Files>(&*decoded);
  CHECK(files != nullptr);
  if (files == nullptr) {
    return;
  }

  const proto::FilesOut borrowed = proto::Borrow(*files);
  const auto sent = proto::Encode(borrowed);

  CHECK(sent.has_value());
  if (sent.has_value()) {
    CHECK(sent->bytes == Raw({3, 9, 0, 0, 0, 0, 0, 0, 0}));
    CHECK(sent->fds ==
          (std::vector<int>{files->plain.Get(), files->pages.fd.Get()}));
  }
  CHECK(files->plain.Valid());
}

// A `framed` packet: the box's `x` and label "a", then `tag`, `visible`,
// `mode` and `offset`.
Bytes Framed(int x, int tag) {
  return Raw({5, x, 0, 0, 0, 1, 0, 'a', tag, 1, 4, 0xFF, 0xFF, 0xFF, 0xFF});
}

void TestAFieldsDefaultIsItsMembersInitialValue() {
  const proto::Framed fresh;

  Expect(fresh.box.x == 0);
  Expect(fresh.tag == 7);
  Expect(fresh.visible);
  Expect(fresh.mode == proto::Mode::kOff);
  Expect(fresh.offset == -1);
}

void TestAStructFieldIsEncodedInPlaceAndDecodedBack() {
  proto::Framed sent;
  sent.box.x = 4;
  sent.box.label = "a";
  sent.tag = 9;
  sent.visible = false;
  sent.mode = proto::Mode::kOnState;
  sent.offset = 2;

  const auto encoded = proto::Encode(sent);

  Expect(encoded.has_value());
  const Bytes bytes = encoded.has_value() ? encoded->bytes : Bytes{};
  Expect(bytes == Raw({5, 4, 0, 0, 0, 1, 0, 'a', 9, 0, 3, 2, 0, 0, 0}));
  const auto decoded = proto::DecodeFromLeft(Packet(bytes));
  const auto *framed = Get<proto::Framed>(decoded);
  const proto::Framed back = framed != nullptr ? *framed : proto::Framed{};
  Expect(back.box.x == 4);
  Expect(back.box.label == "a");
  Expect(back.tag == 9);
  Expect(!back.visible);
  Expect(back.mode == proto::Mode::kOnState);
  Expect(back.offset == 2);
}

void TestAStructFieldIsCheckedLikeTheStructsOwnFields() {
  Expect(Accepted(Framed(9, 7)));
  Expect(Rejected(Framed(10, 7)) == "rect: x out of range");
  Expect(Rejected(Raw({5, 0, 0, 0, 0, 1, 0})) ==
         "message length does not match its fields");
  proto::Framed sent;
  sent.box.x = 10;
  Expect(!proto::Encode(sent).has_value());
  sent.box.x = 0;
  sent.box.label = "toolong";
  Expect(!proto::Encode(sent).has_value());
}

// A `chunk` packet: its tag, then the byte count of its optional `body`.
Bytes ChunkPacket(int tag, std::uint64_t body_bytes) {
  Bytes bytes = Raw({6, tag});
  for (int shift = 0; shift < 64; shift += 8) {
    bytes.push_back(static_cast<std::byte>((body_bytes >> shift) & 0xFFU));
  }
  return bytes;
}

// Covers: text-editor R9, R10
void TestAMemfdCountIsSixtyFourBitsUpToTwoToTheSixtyThreeMinusOne() {
  const std::uint64_t large = std::uint64_t{1} << 40;
  const std::uint64_t top = (std::uint64_t{1} << 63) - 1;
  for (const std::uint64_t bytes : {large, top}) {
    Bytes packet = Raw({7});
    for (int shift = 0; shift < 64; shift += 8) {
      packet.push_back(static_cast<std::byte>((bytes >> shift) & 0xFFU));
    }
    UniqueFd write_end;
    Incoming incoming = Packet(packet);
    incoming.fds.push_back(Pipe(&write_end));

    const auto decoded = proto::DecodeFromLeft(std::move(incoming));

    const auto *file = Get<proto::HugeFile>(decoded);
    if (file == nullptr) {
      return;
    }
    CHECK(file->file.bytes == bytes);
  }
  const Bytes beyond = Raw({7, 0, 0, 0, 0, 0, 0, 0, 0x80});
  UniqueFd write_end;
  Incoming incoming = Packet(beyond);
  incoming.fds.push_back(Pipe(&write_end));
  CHECK(Problem(proto::DecodeFromLeft(std::move(incoming))) ==
        "huge-file: file out of range");
  CHECK(ReaderIsClosed(write_end));
}

// Calls `check` with the chunk that a packet of tag 5 and no bytes decodes as.
template <typename Check>
void WithTheEmptyChunk(const Check &check) {
  const auto decoded = proto::DecodeFromLeft(Packet(ChunkPacket(5, 0)));
  const auto *chunk = Get<proto::Chunk>(decoded);
  CHECK(chunk != nullptr);
  if (chunk != nullptr) {
    check(*chunk);
  }
}

// Checks that `sent` is the packet of tag 5 and no bytes, with no descriptor.
template <typename Sent>
void CheckEncodedAsTheEmptyChunk(const Sent &sent) {
  CHECK(sent.has_value());
  if (sent.has_value()) {
    CHECK(sent->bytes == ChunkPacket(5, 0));
    CHECK(sent->fds.empty());
  }
}

// Covers: text-editor R9, R10
void TestAnOptionalMemfdWithNoBytesBringsNoDescriptor() {
  WithTheEmptyChunk([](const proto::Chunk &chunk) {
    CHECK(chunk.tag == 5);
    CHECK(chunk.body.bytes == 0);
    CHECK(!chunk.body.fd.Valid());
  });
}

// Covers: text-editor R9, R10
void TestAnOptionalMemfdWithBytesBringsItsDescriptor() {
  UniqueFd write_end;
  Incoming incoming = Packet(ChunkPacket(5, 9));
  incoming.fds.push_back(Pipe(&write_end));
  const int read_end = incoming.fds[0].Get();

  const auto decoded = proto::DecodeFromLeft(std::move(incoming));

  const auto *chunk = Get<proto::Chunk>(decoded);
  if (chunk == nullptr) {
    return;
  }
  CHECK(chunk->body.bytes == 9);
  CHECK(chunk->body.fd.Get() == read_end);
}

// Covers: text-editor R9, R10
void TestAnOptionalMemfdsDescriptorMustMatchItsBytes() {
  UniqueFd first_write;
  Incoming with_none = Packet(ChunkPacket(5, 0));
  with_none.fds.push_back(Pipe(&first_write));
  Incoming without = Packet(ChunkPacket(5, 9));

  CHECK(Problem(proto::DecodeFromLeft(std::move(with_none))) ==
        "chunk: wrong number of descriptors");
  CHECK(ReaderIsClosed(first_write));
  CHECK(Problem(proto::DecodeFromLeft(std::move(without))) ==
        "chunk: wrong number of descriptors");
}

// Covers: text-editor R9, R10
void TestAnOptionalMemfdWithBytesStillHasItsRange() {
  UniqueFd write_end;
  Incoming incoming = Packet(ChunkPacket(5, 1));
  incoming.fds.push_back(Pipe(&write_end));

  CHECK(Problem(proto::DecodeFromLeft(std::move(incoming))) ==
        "chunk: body out of range");
}

// Covers: text-editor R9, R10
void TestAnOptionalMemfdWithNoBytesIsEncodedWithoutADescriptor() {
  CheckEncodedAsTheEmptyChunk(
      proto::Encode(proto::ChunkOut{.tag = 5, .body = {.fd = -1, .bytes = 0}}));
}

// Covers: text-editor R9, R10
void TestAnOptionalMemfdWithBytesIsEncodedWithItsDescriptor() {
  UniqueFd write_end;
  const UniqueFd read_end = Pipe(&write_end);

  const auto sent = proto::Encode(
      proto::ChunkOut{.tag = 5, .body = {.fd = read_end.Get(), .bytes = 9}});

  CHECK(sent.has_value());
  if (sent.has_value()) {
    CHECK(sent->bytes == ChunkPacket(5, 9));
    CHECK(sent->fds == (std::vector<int>{read_end.Get()}));
  }
}

// Covers: text-editor R9, R10
void TestAnOptionalMemfdIsRefusedForADescriptorWithNoBytesOrNoDescriptor() {
  UniqueFd write_end;
  const UniqueFd read_end = Pipe(&write_end);

  CHECK(!proto::Encode(proto::ChunkOut{5, {read_end.Get(), 0}}).has_value());
  CHECK(!proto::Encode(proto::ChunkOut{5, {-1, 9}}).has_value());
  CHECK(!proto::Encode(proto::ChunkOut{5, {read_end.Get(), 1}}).has_value());
}

// Covers: text-editor R9, R10
void TestABorrowedOptionalMemfdEncodesAsTheDecodedMessage() {
  WithTheEmptyChunk([](const proto::Chunk &chunk) {
    CheckEncodedAsTheEmptyChunk(proto::Encode(proto::Borrow(chunk)));
  });
}

// Covers: scene-workers R4, R7: an encoder takes an integer at either end of
// its range.
void TestAnEncoderTakesAnIntegerAtEitherEndOfItsRange() {
  for (const int ranged : {2, 9}) {
    proto::Scalars scalars = GoodScalars();
    scalars.ranged = static_cast<std::uint16_t>(ranged);
    CHECK(proto::Encode(scalars).has_value());
  }
  for (const std::int32_t value : {-3, 3}) {
    proto::Scalars scalars = GoodScalars();
    scalars.signed_ = value;
    CHECK(proto::Encode(scalars).has_value());
  }
}

// Covers: scene-workers R4, R7: a string and a list are taken at either end of
// their lengths, by the encoder and by the decoder.
void TestAStringAndAListAreTakenAtEitherEndOfTheirLengths() {
  proto::Texts texts;
  texts.name = "a";
  texts.rects.assign(1, proto::Rect{.x = 0, .label = "a"});
  CHECK(proto::Encode(texts).has_value());
  texts.name = "12345678";
  texts.rects.assign(3, proto::Rect{.x = 0, .label = "a"});
  CHECK(proto::Encode(texts).has_value());

  const Bytes one = OneRect();
  Bytes three;
  for (int rect = 0; rect < 3; ++rect) {
    three.insert(three.end(), one.begin(), one.end());
  }
  CHECK(Accepted(Texts("a", three, 3)));
}

// Covers: text-editor R9, R10: a memfd that may have no bytes is taken at
// either end of its range, by the decoder and by the encoder.
void TestAnOptionalMemfdIsTakenAtEitherEndOfItsRange() {
  for (const std::uint64_t bytes : {2U, 100U}) {
    UniqueFd write_end;
    Incoming incoming = Packet(ChunkPacket(5, bytes));
    incoming.fds.push_back(Pipe(&write_end));
    const auto decoded = proto::DecodeFromLeft(std::move(incoming));
    CHECK(Get<proto::Chunk>(decoded) != nullptr);

    UniqueFd other_write;
    const UniqueFd read_end = Pipe(&other_write);
    CHECK(
        proto::Encode(proto::ChunkOut{5, {read_end.Get(), bytes}}).has_value());
  }
}

// Covers: text-editor R9, R10: descriptor 0 is a descriptor.
void TestDescriptorZeroIsADescriptorForAnOptionalMemfd() {
  CHECK(!proto::Encode(proto::ChunkOut{5, {0, 0}}).has_value());
  CHECK(proto::Encode(proto::ChunkOut{5, {0, 9}}).has_value());
}

// Covers: text-editor R9, R10: a memfd of 1 byte to 2^63 - 1 is taken, by the
// decoder and by the encoder, and descriptor 0 is a descriptor.
void TestAHugeMemfdIsTakenFromOneByteToTheTop() {
  const std::uint64_t top = (std::uint64_t{1} << 63) - 1;
  UniqueFd write_end;
  Incoming incoming = Packet(Raw({7, 1, 0, 0, 0, 0, 0, 0, 0}));
  incoming.fds.push_back(Pipe(&write_end));
  const auto decoded = proto::DecodeFromLeft(std::move(incoming));
  CHECK(Get<proto::HugeFile>(decoded) != nullptr);

  CHECK(proto::Encode(proto::HugeFileOut{{0, 1}}).has_value());
  const auto sent = proto::Encode(proto::HugeFileOut{{.fd = 0, .bytes = top}});
  CHECK(sent.has_value());
  if (sent.has_value()) {
    CHECK(sent->bytes == Raw({7, 255, 255, 255, 255, 255, 255, 255, 127}));
  }
  CHECK(!proto::Encode(proto::HugeFileOut{{0, 0}}).has_value());
  CHECK(!proto::Encode(proto::HugeFileOut{{0, top + 1}}).has_value());
  CHECK(!proto::Encode(proto::HugeFileOut{{-1, 1}}).has_value());
}

// Covers: scene-workers R4: the longest leads of the two and three byte forms
// and the first of the three byte forms are taken, and a sequence cut short
// after other characters is not.
void TestTheLeadsAtTheEndsOfTheMultiByteFormsAreChecked() {
  for (const char *text : {"\xDF\xBF", "\xEF\xBF\xBF", "\xE0\xA0\x80"}) {
    CHECK(Accepted(Texts(text, OneRect(), 1)));
  }
  CHECK(Rejected(Texts("a\xE2\x82", OneRect(), 1)) ==
        "texts: name is not UTF-8 or holds a NUL");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

int main() {
  TestAHelloEncodesToItsFields();
  TestAHelloDecodes();
  TestEitherSideMaySendHello();
  TestEveryScalarDecodesInLittleEndian();
  TestTextsAndListsDecode();
  TestAMessageWithDescriptorsOwnsThemInFieldOrder();
  TestAMessageWithNoFieldsDecodes();
  TestAnUnknownIdIsRejected();
  TestAnIdTheOtherSideSendsIsRejected();
  TestAnEmptyPacketIsRejected();
  TestATruncatedPacketIsRejected();
  TestOtherControlDataIsRejected();
  TestALengthThatIsNotTheFieldsIsRejected();
  TestAnIntegerOutsideItsRangeIsRejected();
  TestAnEnumOutsideItsValuesIsRejected();
  TestABoolThatIsNotZeroOrOneIsRejected();
  TestASignedIntegerOutsideItsRangeIsRejected();
  TestAStringOutsideItsLengthsIsRejected();
  TestAStringWithANulIsRejected();
  TestAStringThatIsNotUtf8IsRejected();
  TestAListOutsideItsCountsIsRejected();
  TestAListElementIsCheckedLikeAField();
  TestAMemfdSizeOutsideItsRangeIsRejected();
  TestTheWrongNumberOfDescriptorsIsRejected();
  TestEveryRejectionClosesTheDescriptors();
  TestTheChecksRunInAFixedOrder();
  TestPeekIdNamesKnownIds();
  TestAgreeGivesTheVersionBothSpeak();
  TestTheLimitsAreTheSchemas();
  TestAnEncodedMessageDecodesToItself();
  TestAnEncoderRefusesWhatTheDecoderRejects();
  TestAnEncoderRefusesBadTextsAndLists();
  TestAnEncodedListDecodesBack();
  TestAMessageWithNothingEncodesToItsId();
  TestAnOutgoingMessageBorrowsItsDescriptors();
  TestAnOutgoingMessageIsRefusedForABadDescriptorOrSize();
  TestBorrowEncodesAsTheDecodedMessage();
  TestAFieldsDefaultIsItsMembersInitialValue();
  TestAStructFieldIsEncodedInPlaceAndDecodedBack();
  TestAStructFieldIsCheckedLikeTheStructsOwnFields();
  TestAMemfdCountIsSixtyFourBitsUpToTwoToTheSixtyThreeMinusOne();
  TestAnOptionalMemfdWithNoBytesBringsNoDescriptor();
  TestAnOptionalMemfdWithBytesBringsItsDescriptor();
  TestAnOptionalMemfdsDescriptorMustMatchItsBytes();
  TestAnOptionalMemfdWithBytesStillHasItsRange();
  TestAnOptionalMemfdWithNoBytesIsEncodedWithoutADescriptor();
  TestAnOptionalMemfdWithBytesIsEncodedWithItsDescriptor();
  TestAnOptionalMemfdIsRefusedForADescriptorWithNoBytesOrNoDescriptor();
  TestABorrowedOptionalMemfdEncodesAsTheDecodedMessage();
  TestAnEncoderTakesAnIntegerAtEitherEndOfItsRange();
  TestAStringAndAListAreTakenAtEitherEndOfTheirLengths();
  TestAnOptionalMemfdIsTakenAtEitherEndOfItsRange();
  TestDescriptorZeroIsADescriptorForAnOptionalMemfd();
  TestAHugeMemfdIsTakenFromOneByteToTheTop();
  TestTheLeadsAtTheEndsOfTheMultiByteFormsAreChecked();
  return check_status();
}
