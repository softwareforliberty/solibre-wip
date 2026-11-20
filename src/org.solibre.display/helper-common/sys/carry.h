// What a session's step becomes for the loop: its messages encoded with the
// interface's generated encoder. Templates, so helper-common names no
// protocol header.
#ifndef SOLIBRE_DISPLAY_HELPER_COMMON_SYS_CARRY_H_
#define SOLIBRE_DISPLAY_HELPER_COMMON_SYS_CARRY_H_

#include <utility>
#include <variant>

#include "helper-common/core/step.h"
#include "helper-common/sys/serve.h"

namespace solibre::display {

/// The loop's reaction to `step`: each message encoded by `Codec::Encode`, a
/// function of each alternative of `Message` that gives a packet or an error,
/// in order, with its descriptors borrowed from the message. `end`, `fatal`
/// and the lines are copied. A message that cannot be encoded ends the
/// connection, and nothing is sent.
template <typename Codec, typename Message>
[[nodiscard]] Reaction CarryStep(const Step<Message> &step) {
  Reaction reaction;
  reaction.end = step.end;
  reaction.fatal = step.fatal;
  reaction.lines = step.lines;
  for (const Message &message : step.send) {
    auto packet = std::visit(
        [](const auto &sent) { return Codec::Encode(sent); }, message);
    if (!packet) {
      reaction.send.clear();
      reaction.end = true;
      return reaction;
    }
    reaction.send.push_back(std::move(*packet));
  }
  return reaction;
}

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_HELPER_COMMON_SYS_CARRY_H_
