// Covers: seat-helper-split R3, R4, R35
//
// What a session's step becomes for the loop, over a stand-in codec: each
// message encoded with the interface's encoder, in order with its borrowed
// descriptors, and the end, the fatal error and the lines copied.
#include "helper-common/sys/carry.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <variant>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "helper-common/core/step.h"
#include "helper-common/sys/serve.h"
#include "shared/transport.h"

namespace {

using solibre::display::CarryStep;
using solibre::display::EncodeError;
using solibre::display::Outgoing;
using solibre::display::Reaction;
using solibre::display::Step;

struct Greeting {
  std::uint8_t number = 0;
};

// A message that carries a descriptor, borrowed until the send.
struct Passed {
  int fd = -1;
};

// A message the codec cannot encode.
struct Unencodable {};

using Message = std::variant<Greeting, Passed, Unencodable>;

// The stand-in for a generated codec: one byte for a greeting, none and a
// descriptor for a passed message.
struct FakeCodec {
  static std::expected<Outgoing, EncodeError> Encode(const Greeting &message) {
    return Outgoing{.bytes = {static_cast<std::byte>(message.number)},
                    .fds = {}};
  }
  static std::expected<Outgoing, EncodeError> Encode(const Passed &message) {
    return Outgoing{.bytes = {}, .fds = {message.fd}};
  }
  static std::expected<Outgoing, EncodeError> Encode(
      [[maybe_unused]] const Unencodable &message) {
    return std::unexpected(EncodeError{"cannot"});
  }
};

// The codec as the callable `CarryStep` takes: any alternative of `Message`.
const auto kEncode = [](const auto &message) {
  return FakeCodec::Encode(message);
};

void TestAnEmptyStepIsAnEmptyReaction() {
  const Reaction reaction = CarryStep(Step<Message>{}, kEncode);
  CHECK(reaction.send.empty());
  CHECK(!reaction.end);
  CHECK(!reaction.fatal);
  CHECK(reaction.lines.empty());
}

void TestEachMessageIsEncodedInOrderWithItsDescriptor() {
  constexpr int kDescriptor = 17;
  Step<Message> step;
  step.send.emplace_back(Greeting{1});
  step.send.emplace_back(Passed{kDescriptor});
  step.send.emplace_back(Greeting{2});
  const Reaction reaction = CarryStep(step, kEncode);
  CHECK(reaction.send.size() == 3);
  if (reaction.send.size() != 3) {
    return;
  }
  CHECK(reaction.send[0].bytes.size() == 1);
  CHECK(reaction.send[0].bytes[0] == std::byte{1});
  CHECK(reaction.send[1].fds == std::vector<int>{kDescriptor});
  CHECK(reaction.send[2].bytes[0] == std::byte{2});
  CHECK(!reaction.end);
}

void TestTheEndTheFatalErrorAndTheLinesAreCopied() {
  Step<Message> step;
  step.end = true;
  step.fatal = true;
  step.lines = {"one", "two"};
  const Reaction reaction = CarryStep(step, kEncode);
  CHECK(reaction.end);
  CHECK(reaction.fatal);
  CHECK((reaction.lines == std::vector<std::string>{"one", "two"}));
}

void TestAMessageThatCannotBeEncodedEndsTheConnectionAndSendsNothing() {
  Step<Message> step;
  step.send.emplace_back(Greeting{1});
  step.send.emplace_back(Unencodable{});
  step.lines = {"kept"};
  const Reaction reaction = CarryStep(step, kEncode);
  CHECK(reaction.send.empty());
  CHECK(reaction.end);
  CHECK(!reaction.fatal);
  CHECK((reaction.lines == std::vector<std::string>{"kept"}));
}

}  // namespace

int main() {
  TestAnEmptyStepIsAnEmptyReaction();
  TestEachMessageIsEncodedInOrderWithItsDescriptor();
  TestTheEndTheFatalErrorAndTheLinesAreCopied();
  TestAMessageThatCannotBeEncodedEndsTheConnectionAndSendsNothing();
  return check_status();
}
