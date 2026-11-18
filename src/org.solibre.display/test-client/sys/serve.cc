#include "serve.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "core/client.h"
#include "protocol/app.h"
#include "sys/connection.h"
#include "sys/console.h"

namespace solibre::display {

namespace {

namespace app = protocol::app;

// Prints `test-client: <problem>` and gives the exit status.
int Problem(std::string_view problem) {
  PrintLine("test-client: " + std::string(problem));
  return 1;
}

// Encodes and sends one message: empty when it was sent, and otherwise the
// status to end with. A message our own code builds that the encoder refuses
// is a bug, which ends the client; a connection that has ended is the end of
// the client's work.
std::optional<int> Send(int fd, const ClientMessage &message) {
  const auto packet = std::visit(
      [](const auto &concrete) { return Encode(concrete); }, message);
  if (!packet) {
    return Problem(packet.error().problem);
  }
  if (!SendPacket(fd, *packet)) {
    return 0;
  }
  return std::nullopt;
}

}  // namespace

int Serve(int fd, Client &client) {
  while (true) {
    auto next = NextMessage(fd);
    if (!next) {
      return Problem(next.error());
    }
    const std::optional<app::FromWorker> message = *std::move(next);
    if (!message) {
      return 0;
    }
    const ClientStep step = client.Handle(*message);
    for (const ClientMessage &reply : step.send) {
      if (const auto ended = Send(fd, reply)) {
        return *ended;
      }
    }
    if (step.exit) {
      if (*step.exit != 0) {
        PrintLine("test-client: " + step.problem);
      }
      return *step.exit;
    }
  }
}

}  // namespace solibre::display
