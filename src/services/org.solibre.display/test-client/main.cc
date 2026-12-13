// The test client (R49, R50): an app that opens one themed window through its
// scene worker, to show the display working. It connects to the app socket and
// answers what the worker sends, as `Client` says and `Serve` carries out. It
// owns the swatch's memory and decides nothing about the window.
#include <solibre/paths.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/client.h"
#include "shared/runtime_layout.h"
#include "shared/sealed.h"
#include "shared/transport.h"
#include "sys/console.h"
#include "sys/serve.h"

namespace {

constexpr int kUsageStatus = 2;

// Prints `test-client: <what failed>: <reason>` and gives the exit status.
int Fail(std::string_view what, int error) {
  solibre::display::PrintLine("test-client: " +
                              solibre::display::FailureText(what, error));
  return 1;
}

}  // namespace

int main(int argc, char **argv) {
  const std::span<const char *const> arguments(argv,
                                               static_cast<std::size_t>(argc));
  const auto title = solibre::display::TitleOf(arguments);
  if (!title) {
    solibre::display::PrintLine("usage: test-client <title>");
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
  solibre::display::Client client(*title, swatch->fd.Get());
  return solibre::display::Serve(socket->Get(), client);
}
