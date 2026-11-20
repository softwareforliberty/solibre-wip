#include "sys/process_client.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "core/helper_state.h"
#include "core/process_queue.h"
#include "protocol/processes.h"
#include "shared/transport.h"
#include "shared/unique_fd.h"
#include "sys/helper_connection.h"
#include "sys/helper_link.h"
#include "sys/helper_read.h"

namespace solibre::display {

namespace {

namespace processes = protocol::processes;

// The packet of a request that is kept: its descriptors are borrowed from the
// queue until it is answered.
std::expected<Outgoing, EncodeError> Encoded(const ProcessRequest &request) {
  return std::visit(
      [](const auto &sent) -> std::expected<Outgoing, EncodeError> {
        using Request = std::decay_t<decltype(sent)>;
        if constexpr (std::is_same_v<Request, StartWorkerRequest>) {
          return processes::Encode(
              processes::StartWorkerOut{sent.app.Get(), sent.channel.Get()});
        } else if constexpr (std::is_same_v<Request, StartAppRequest>) {
          return processes::Encode(processes::StartApp{sent.title});
        } else {
          return processes::Encode(sent);
        }
      },
      request);
}

}  // namespace

std::expected<std::unique_ptr<ProcessClient>, int> ProcessClient::Create(
    std::string path, Clock *clock) {
  auto connection = Connection::Create(std::move(path), clock);
  if (!connection) {
    return std::unexpected(connection.error());
  }
  return std::unique_ptr<ProcessClient>(new ProcessClient(
      *std::move(connection), clock != nullptr ? *clock : SystemClock()));
}

std::expected<void, int> ProcessClient::StartAtStart(double started_at) {
  const double give_up_at = started_at + HelperState::kStartMs;
  std::string problem = "the helper's hello was refused";
  // The empty claim and its reply are part of each try: an end before the
  // reply is a try not made, and the wait runs to the same deadline.
  const auto claim = [this, give_up_at, &problem](
                         const HelperLink &link) -> std::expected<void, int> {
    const auto packet = processes::Encode(processes::Claim{});
    if (!packet || !link.Send(*packet)) {
      return std::unexpected(ECONNRESET);
    }
    const double left = std::max(give_up_at - clock_->NowMs(), 0.0);
    const auto reply = ReadFrom<ProcessesInterface>(
        link, std::chrono::milliseconds(static_cast<std::int64_t>(left)));
    if (!reply) {
      problem = reply.error().problem;
      return std::unexpected(reply.error().error);
    }
    const auto *answer = std::get_if<processes::Reply>(&*reply);
    if (answer == nullptr || answer->status != processes::ReplyStatus::kOk) {
      problem = "the claim was not answered ok";
      return std::unexpected(EPROTO);
    }
    return {};
  };
  if (const auto connected = connection_.ConnectAtStart(started_at, claim);
      !connected) {
    // A protocol error is kept for `display.cc` as any other is (R16).
    if (connected.error() == EPROTO) {
      pending_.Found(connection_, false, problem);
    }
    return connected;
  }
  queue_.Connected();
  static_cast<void>(queue_.Claimed());
  return {};
}

Reached ProcessClient::OnTimer() {
  const Reached reached = connection_.OnTimer();
  if (reached.kind == Reached::Kind::kConnected) {
    queue_.Connected();
  }
  return reached;
}

void ProcessClient::Claim(const processes::Claim &claim) {
  awaiting_claim_ = true;
  const auto packet = processes::Encode(claim);
  if (!packet || !connection_.Connected() || !connection_.Send(*packet)) {
    Drain(true, {});
  }
}

bool ProcessClient::Send(const HeldRequest &held) {
  const auto packet = Encoded(held.request);
  return packet && connection_.Connected() && connection_.Send(*packet);
}

void ProcessClient::SendNewest() {
  // A failed send is the end of the connection, which the drain confirms.
  if (!Send(queue_.Newest())) {
    Drain(true, {});
  }
}

void ProcessClient::StartWorker(const ProcessPurpose &purpose, UniqueFd app,
                                UniqueFd channel) {
  if (queue_.Add(purpose,
                 StartWorkerRequest{std::move(app), std::move(channel)})) {
    SendNewest();
  }
}

void ProcessClient::Signal(const ProcessPurpose &purpose,
                           const processes::Signal &signal) {
  if (queue_.Add(purpose, signal)) {
    SendNewest();
  }
}

std::expected<void, int> ProcessClient::StartApp(const ProcessPurpose &purpose,
                                                 const std::string &title) {
  if (!processes::Encode(processes::StartApp{title})) {
    return std::unexpected(EINVAL);
  }
  if (queue_.Add(purpose, StartAppRequest{title})) {
    SendNewest();
  }
  return {};
}

bool ProcessClient::Read(bool ended, std::string problem) {
  bool claim_answered = false;
  const bool drained = connection_.Drain(
      [this, &problem, &claim_answered](
          std::expected<processes::FromHelper, DecodeError> message) {
        if (!message) {
          problem = message.error().problem;
        } else if (std::holds_alternative<processes::Stopping>(*message)) {
          pending_.SawStopping();
        } else if (const auto *reply =
                       std::get_if<processes::Reply>(&*message)) {
          if (awaiting_claim_) {
            // R19: the reply to the claim, which is `ok` or a protocol error.
            awaiting_claim_ = false;
            claim_answered = reply->status == processes::ReplyStatus::kOk;
            problem = claim_answered ? "" : "the claim was not answered ok";
          } else if (const auto purpose = queue_.Answered()) {
            events_.emplace_back(ProcessAnswer{*purpose, *reply});
          } else {
            problem = "a reply nobody asked for";
          }
        } else if (const auto *gone = std::get_if<processes::Ended>(&*message);
                   gone != nullptr && !awaiting_claim_) {
          events_.emplace_back(*gone);
        } else {
          problem = "a message nobody asked for";
        }
        return problem.empty();
      });
  ended = ended || drained;
  if (ended) {
    awaiting_claim_ = false;
    queue_.Lost();
  }
  const bool release = claim_answered && !ended && problem.empty();
  pending_.Found(connection_, ended, std::move(problem));
  return release;
}

void ProcessClient::Drain(bool ended, std::string problem) {
  // Every request that waited for the claim is sent, in order. A send that
  // fails finds the end, which holds them again.
  if (!Read(ended, std::move(problem))) {
    return;
  }
  for (const HeldRequest *held : queue_.Claimed()) {
    if (!Send(*held)) {
      static_cast<void>(Read(true, {}));
      return;
    }
  }
}

void ProcessClient::OnReadable() { Drain(false, {}); }

}  // namespace solibre::display
