#include "core/process_session.h"

#include <cstdint>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>

#include "core/processes.h"
#include "helper-common/core/step.h"
#include "protocol/processes.h"

namespace solibre::display {

namespace {

namespace processes = protocol::processes;

using Out = Step<ProcessMessage>;

}  // namespace

ProcessSession::ProcessSession(ProcessOps &ops) : ops_(&ops), processes_(ops) {}

Step<ProcessMessage> ProcessSession::Begin() {
  return Out::Sends(processes::Hello{.min_version = processes::kMinVersion,
                                     .max_version = processes::kMaxVersion});
}

Step<ProcessMessage> ProcessSession::Stopping() {
  stopping_ = true;
  return Out::Sends(processes::Stopping{});
}

Step<ProcessMessage> ProcessSession::Receive(processes::FromCore &&message) {
  if (ended_) {
    return Out::Ends();
  }
  Step<ProcessMessage> step = Dispatch(std::move(message));
  ended_ = step.end;
  return step;
}

Step<ProcessMessage> ProcessSession::Dispatch(processes::FromCore &&message) {
  if (const auto *hello = std::get_if<processes::Hello>(&message)) {
    greeted_ = !greeted_ && processes::Agree(*hello).has_value();
    return greeted_ ? Step<ProcessMessage>{} : Out::Ends();
  }
  if (!greeted_) {
    return Out::Ends();
  }
  if (const auto *claim = std::get_if<processes::Claim>(&message)) {
    if (claimed_) {
      return Out::Ends();
    }
    claimed_ = true;
    return Claim(*claim);
  }
  return claimed_ ? Answer(std::move(message)) : Out::Ends();
}

// A request after the claim: through `Processes`, which answers it.
Step<ProcessMessage> ProcessSession::Answer(processes::FromCore &&message) {
  return std::visit(
      [this](auto &&request) -> Step<ProcessMessage> {
        using Request = std::decay_t<decltype(request)>;
        if constexpr (std::is_same_v<Request, processes::Hello> ||
                      std::is_same_v<Request, processes::Claim>) {
          return Out::Ends();
        } else {
          auto handled =
              processes_.Handle(std::forward<decltype(request)>(request));
          if constexpr (std::is_same_v<decltype(handled), Started>) {
            waiting_ = handled.waiting;
            return Out::Sends(handled.reply);
          } else {
            return Out::Sends(handled);
          }
        }
      },
      std::move(message));
}

// R10: the sweep for an empty claim happens before the `ok`, which then comes
// before the `ended`s.
Step<ProcessMessage> ProcessSession::Claim(const processes::Claim &request) {
  const Claimed claimed = processes_.Handle(request);
  if (claimed.invalid) {
    return Out::Ends();
  }
  Step<ProcessMessage> step = Out::Sends(claimed.reply);
  step.lines = claimed.lines;
  for (const std::int32_t pid : claimed.gone) {
    step.send.emplace_back(processes::Ended{
        .pid = pid, .how = processes::EndedHow::kGone, .value = 0});
  }
  return step;
}

Step<ProcessMessage> ProcessSession::Reaped(std::int32_t pid,
                                            processes::EndedHow how,
                                            std::int32_t value) {
  if (auto ended = processes_.Ended(pid, how, value)) {
    return Out::Sends(*ended);
  }
  return {};
}

Step<ProcessMessage> ProcessSession::GoneClaims() {
  Step<ProcessMessage> step;
  for (const std::int32_t pid : ops_->Gone()) {
    if (auto ended = processes_.Ended(pid, processes::EndedHow::kGone, 0)) {
      step.send.emplace_back(*ended);
    }
  }
  return step;
}

void ProcessSession::Delivered(bool sent) {
  const std::optional<std::int32_t> pid = std::exchange(waiting_, std::nullopt);
  if (!pid) {
    return;
  }
  if (sent) {
    ops_->Release(*pid);
  } else {
    ops_->Abandon(*pid);
  }
}

Step<ProcessMessage> ProcessSession::Finish() {
  Step<ProcessMessage> step;
  if (const auto pid = std::exchange(waiting_, std::nullopt)) {
    ops_->Abandon(*pid);
  }
  if (claimed_ || stopping_) {
    step.lines = Sweep(*ops_);
  }
  return step;
}

}  // namespace solibre::display
