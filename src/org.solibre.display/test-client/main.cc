// The test client (R49, R50): an app that opens one themed window through its
// scene worker, to show the display working. It connects to the app socket,
// agrees a version with its worker, and answers what the worker sends, as
// `Client` says. It owns the swatch's memory and decides nothing about the
// window.
#include <solibre/paths.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "core/client.h"
#include "protocol/app.h"
#include "shared/runtime_layout.h"
#include "shared/sealed.h"
#include "sys/connection.h"
#include "sys/console.h"

namespace {

using solibre::display::Client;
using solibre::display::ClientMessage;
using solibre::display::PrintLine;
namespace app = solibre::display::protocol::app;

constexpr int kUsageStatus = 2;
constexpr std::size_t kMaxTitle = 64;

// Prints `test-client: <what failed>: <reason>` and gives the exit status.
int Fail(std::string_view what, int error) {
  PrintLine("test-client: " + solibre::display::FailureText(what, error));
  return 1;
}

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
  if (!solibre::display::SendPacket(fd, *packet)) {
    return 0;
  }
  return std::nullopt;
}

// The worker's `hello`, which must name a version this client speaks: -1 when
// it does, and otherwise the status to end with.
int CheckHello(int fd) {
  auto first = solibre::display::NextMessage(fd);
  if (!first) {
    return Problem(first.error());
  }
  const std::optional<app::FromWorker> message = *std::move(first);
  if (!message) {
    return 0;
  }
  const auto *hello = std::get_if<app::Hello>(&*message);
  if (hello == nullptr) {
    return Problem("expected hello");
  }
  return app::Agree(*hello) ? -1 : Problem("no common version");
}

// Answers the worker until it is done: the client's exit status.
int Run(int fd, Client &client) {
  while (true) {
    auto next = solibre::display::NextMessage(fd);
    if (!next) {
      return Problem(next.error());
    }
    const std::optional<app::FromWorker> message = *std::move(next);
    if (!message) {
      return 0;
    }
    const solibre::display::ClientStep step = client.Handle(*message);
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

}  // namespace

int main(int argc, char **argv) {
  const std::span<char *> arguments(argv, static_cast<std::size_t>(argc));
  if (arguments.size() != 2 || std::string_view(arguments[1]).empty() ||
      std::string_view(arguments[1]).size() > kMaxTitle) {
    PrintLine("usage: test-client <title>");
    return kUsageStatus;
  }
  auto swatch = solibre::display::MakeSealed(solibre::display::kSwatchBytes);
  if (!swatch) {
    return Fail("swatch", swatch.error());
  }
  const std::vector<std::uint32_t> pixels = solibre::display::SwatchPixels();
  std::memcpy(swatch->mapping.Data(), pixels.data(),
              solibre::display::kSwatchBytes);
  const std::string path = std::string(SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE) +
                           '/' + std::string(solibre::display::kAppSocketPath);
  const auto socket = solibre::display::ConnectTo(path);
  if (!socket) {
    return Fail("connect", socket.error());
  }
  if (const int checked = CheckHello(socket->Get()); checked >= 0) {
    return checked;
  }
  Client client(arguments[1], swatch->fd.Get());
  return Run(socket->Get(), client);
}
