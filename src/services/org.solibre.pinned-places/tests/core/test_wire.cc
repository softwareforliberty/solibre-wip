// Covers: pinned-folders R14, R15, R18
//
// The messages as core types: each one encodes and decodes to itself, and
// each packet that is not a message the receiver takes is an error value.
#include "core/wire.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <initializer_list>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "core/pin_list.h"
#include "core/pin_types.h"

// The wire's bytes and limits are the spec's.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::pinned_places::Answer;
using solibre::pinned_places::Changed;
using solibre::pinned_places::ClientEvent;
using solibre::pinned_places::DecodeClient;
using solibre::pinned_places::DecodeService;
using solibre::pinned_places::DropRequest;
using solibre::pinned_places::EncodeAnswer;
using solibre::pinned_places::EncodeChanged;
using solibre::pinned_places::EncodeHello;
using solibre::pinned_places::EncodeRequest;
using solibre::pinned_places::EncodeVersionRefused;
using solibre::pinned_places::EncodeWelcome;
using solibre::pinned_places::FollowRequest;
using solibre::pinned_places::Hello;
using solibre::pinned_places::List;
using solibre::pinned_places::Packet;
using solibre::pinned_places::PinRequest;
using solibre::pinned_places::Refusal;
using solibre::pinned_places::Request;
using solibre::pinned_places::ServiceEvent;
using solibre::pinned_places::UnpinRequest;
using solibre::pinned_places::VersionRefused;
using solibre::pinned_places::Welcome;

constexpr bool kNoControl = false;

// The packet of the bytes given.
Packet Bytes(std::initializer_list<int> values) {
  Packet packet;
  for (const int value : values) {
    packet.push_back(static_cast<std::byte>(value));
  }
  return packet;
}

// Appends a string the wire's way: a 16-bit length, then the bytes.
void AppendText(Packet &packet, const std::string &text) {
  packet.push_back(static_cast<std::byte>(text.size() & 0xFFU));
  packet.push_back(static_cast<std::byte>(text.size() >> 8U));
  for (const char c : text) {
    packet.push_back(static_cast<std::byte>(c));
  }
}

// A `changed` packet that claims `count` pins, each the path `/a`.
Packet ChangedOf(std::size_t count) {
  Packet packet = Bytes(
      {4, static_cast<int>(count & 0xFFU), static_cast<int>(count >> 8U)});
  for (std::size_t i = 0; i < count; ++i) {
    AppendText(packet, "/a");
  }
  return packet;
}

// What a client reads of `packet`: the event of type `T`, or nothing.
template <typename T>
const T *ServiceOf(
    const std::expected<ServiceEvent, solibre::pinned_places::WireError>
        &event) {
  return event ? std::get_if<T>(&*event) : nullptr;
}

template <typename T>
const T *RequestOf(
    const std::expected<ClientEvent, solibre::pinned_places::WireError>
        &event) {
  if (!event) {
    return nullptr;
  }
  const Request *request = std::get_if<Request>(&*event);
  return request == nullptr ? nullptr : std::get_if<T>(request);
}

void TestWelcomeCarriesTheVersionAndTheList() {
  const auto event =
      DecodeService(EncodeWelcome(1, {"/a", "/b/c"}), kNoControl);
  const auto *welcome = ServiceOf<Welcome>(event);
  CHECK(welcome != nullptr);
  if (welcome != nullptr) {
    CHECK(welcome->version == 1);
    CHECK((welcome->list == List{"/a", "/b/c"}));
  }
}

void TestDoneIsAnAnswerThatRefusesNothing() {
  const auto event = DecodeService(
      EncodeAnswer(Answer{.refused = std::nullopt, .list = {"/a"}}),
      kNoControl);
  const auto *answer = ServiceOf<Answer>(event);
  CHECK(answer != nullptr);
  if (answer != nullptr) {
    CHECK(!answer->refused.has_value());
    CHECK((answer->list == List{"/a"}));
  }
}

void TestRefusedCarriesTheRefusalAndTheList() {
  for (const Refusal why : {Refusal::kInvalidPath, Refusal::kFull}) {
    const auto event = DecodeService(
        EncodeAnswer(Answer{.refused = why, .list = {"/a", "/b"}}), kNoControl);
    const auto *answer = ServiceOf<Answer>(event);
    CHECK(answer != nullptr);
    if (answer != nullptr) {
      CHECK(answer->refused == why);
      CHECK((answer->list == List{"/a", "/b"}));
    }
  }
}

void TestChangedCarriesTheList() {
  const auto event = DecodeService(EncodeChanged({"/x"}), kNoControl);
  const auto *changed = ServiceOf<Changed>(event);
  CHECK(changed != nullptr);
  if (changed != nullptr) {
    CHECK((changed->list == List{"/x"}));
  }
}

void TestAnEmptyListRoundTrips() {
  const auto event = DecodeService(EncodeChanged({}), kNoControl);
  const auto *changed = ServiceOf<Changed>(event);
  CHECK(changed != nullptr);
  if (changed != nullptr) {
    CHECK(changed->list.empty());
  }
}

void TestRefusedUnsupportedVersionIsItsOwnEvent() {
  const auto event = DecodeService(EncodeVersionRefused(), kNoControl);
  CHECK(ServiceOf<VersionRefused>(event) != nullptr);
}

// Checks `packet` decodes to a hello of the versions given.
void CheckHello(const Packet &packet, std::uint16_t low, std::uint16_t high) {
  const auto event = DecodeClient(packet, kNoControl);
  CHECK(event.has_value());
  const auto *hello = event ? std::get_if<Hello>(&*event) : nullptr;
  CHECK(hello != nullptr);
  if (hello != nullptr) {
    CHECK(hello->low == low);
    CHECK(hello->high == high);
  }
}

void TestHelloCarriesTheVersionsASideSpeaks() {
  CheckHello(EncodeHello(), 1, 1);
  CheckHello(EncodeHello(Hello{.low = 2, .high = 5}), 2, 5);
}

void TestAPinRequestRoundTrips() {
  const auto event =
      DecodeClient(EncodeRequest(PinRequest{"/a/b"}), kNoControl);
  const auto *request = RequestOf<PinRequest>(event);
  CHECK(request != nullptr);
  if (request != nullptr) {
    CHECK(request->path == "/a/b");
  }
}

void TestAnUnpinRequestRoundTrips() {
  const auto event =
      DecodeClient(EncodeRequest(UnpinRequest{"/c"}), kNoControl);
  const auto *request = RequestOf<UnpinRequest>(event);
  CHECK(request != nullptr);
  if (request != nullptr) {
    CHECK(request->path == "/c");
  }
}

void TestAFollowRequestRoundTrips() {
  const auto event = DecodeClient(
      EncodeRequest(FollowRequest{.from = "/d", .to = "/e"}), kNoControl);
  const auto *request = RequestOf<FollowRequest>(event);
  CHECK(request != nullptr);
  if (request != nullptr) {
    CHECK(request->from == "/d");
    CHECK(request->to == "/e");
  }
}

void TestADropRequestRoundTrips() {
  const auto event = DecodeClient(EncodeRequest(DropRequest{"/f"}), kNoControl);
  const auto *request = RequestOf<DropRequest>(event);
  CHECK(request != nullptr);
  if (request != nullptr) {
    CHECK(request->path == "/f");
  }
}

void TestAMessageOfTheOtherSidesKindIsAnError() {
  CHECK(!DecodeClient(EncodeWelcome(1, {}), kNoControl).has_value());
  CHECK(!DecodeClient(EncodeAnswer(Answer{}), kNoControl).has_value());
  CHECK(!DecodeClient(EncodeChanged({}), kNoControl).has_value());
  CHECK(!DecodeClient(EncodeVersionRefused(), kNoControl).has_value());
  CHECK(
      !DecodeService(EncodeRequest(PinRequest{"/a"}), kNoControl).has_value());
  CHECK(!DecodeService(EncodeRequest(FollowRequest{"/a", "/b"}), kNoControl)
             .has_value());
  // `hello` is the client's alone, though the codec lets either side send it.
  CHECK(!DecodeService(EncodeHello(), kNoControl).has_value());
}

void TestPacketsThatCarryDescriptorsAreErrors() {
  CHECK(!DecodeClient(EncodeRequest(PinRequest{"/a"}), true).has_value());
  CHECK(!DecodeClient(EncodeHello(), true).has_value());
  CHECK(!DecodeService(EncodeChanged({}), true).has_value());
}

void TestATruncatedOrEmptyPacketIsAnError() {
  Packet cut = EncodeRequest(PinRequest{"/a/b"});
  CHECK(!cut.empty());
  if (!cut.empty()) {
    cut.pop_back();
  }
  CHECK(!DecodeClient(cut, kNoControl).has_value());
  CHECK(!DecodeClient(Packet{}, kNoControl).has_value());
  CHECK(!DecodeService(Packet{}, kNoControl).has_value());
  Packet longer = EncodeRequest(PinRequest{"/a/b"});
  longer.push_back(static_cast<std::byte>(0));
  CHECK(!DecodeClient(longer, kNoControl).has_value());
}

void TestAnUnknownMessageIdIsAnError() {
  CHECK(!DecodeClient(Bytes({99}), kNoControl).has_value());
  CHECK(!DecodeService(Bytes({99}), kNoControl).has_value());
}

void TestAPacketPast32KiBIsAnError() {
  Packet big = ChangedOf(0);
  big.resize(32 * 1024 + 1);
  CHECK(!DecodeService(big, kNoControl).has_value());
}

void TestAPathOf1025BytesIsAnError() {
  Packet packet = Bytes({5});
  AppendText(packet, "/" + std::string(1024, 'a'));
  CHECK(!DecodeClient(packet, kNoControl).has_value());

  Packet longest = Bytes({5});
  AppendText(longest, "/" + std::string(1023, 'a'));
  CHECK(DecodeClient(longest, kNoControl).has_value());
}

void TestAListOf17PinsIsAnErrorAndOf16IsNot() {
  CHECK(DecodeService(ChangedOf(16), kNoControl).has_value());
  CHECK(!DecodeService(ChangedOf(17), kNoControl).has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestWelcomeCarriesTheVersionAndTheList();
  TestDoneIsAnAnswerThatRefusesNothing();
  TestRefusedCarriesTheRefusalAndTheList();
  TestChangedCarriesTheList();
  TestAnEmptyListRoundTrips();
  TestRefusedUnsupportedVersionIsItsOwnEvent();
  TestHelloCarriesTheVersionsASideSpeaks();
  TestAPinRequestRoundTrips();
  TestAnUnpinRequestRoundTrips();
  TestAFollowRequestRoundTrips();
  TestADropRequestRoundTrips();
  TestAMessageOfTheOtherSidesKindIsAnError();
  TestPacketsThatCarryDescriptorsAreErrors();
  TestATruncatedOrEmptyPacketIsAnError();
  TestAnUnknownMessageIdIsAnError();
  TestAPacketPast32KiBIsAnError();
  TestAPathOf1025BytesIsAnError();
  TestAListOf17PinsIsAnErrorAndOf16IsNot();
  return check_status();
}
