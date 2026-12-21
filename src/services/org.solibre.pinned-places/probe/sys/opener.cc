#include "probe/sys/opener.h"

#include <chrono>
#include <cstdio>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/pin_types.h"
#include "pinned_places.h"
#include "probe/core/commands.h"

namespace solibre::pinned_places::probe {

namespace {

constexpr std::string_view kLead = "pinned-places-probe: ";

// The pins of the library, which the probe waits on to a deadline.
class LibraryPins final : public ProbePins {
 public:
  explicit LibraryPins(Pins pins) : pins_(std::move(pins)) {}

  bool AwaitSynced(std::chrono::milliseconds wait) override {
    pins_.AwaitSynced(std::chrono::steady_clock::now() + wait);
    // jscpd:ignore-start (a counterpart of the config service's, each bundle
    // keeping its own)
    return pins_.Synced();
  }

  std::vector<std::string> Pinned() override { return pins_.Pinned(); }

  std::expected<bool, Refusal> Pin(std::string_view path) override {
    return pins_.Pin(path);
  }

  std::expected<bool, Refusal> Unpin(std::string_view path) override {
    return pins_.Unpin(path);
  }

 private:
  // jscpd:ignore-end
  Pins pins_;
};

}  // namespace

std::unique_ptr<ProbePins> LibraryOpener::Open() {
  Options options;
  options.socket_path = socket_path_;
  return std::make_unique<LibraryPins>(Pins::Open(kLead, options));
}

void StdoutOutput::Line(const std::string &text) {
  std::puts(text.c_str());
  std::fflush(stdout);
}

}  // namespace solibre::pinned_places::probe
