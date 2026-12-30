#include "probe/core/commands.h"

#include <expected>
#include <memory>
#include <span>
#include <string>
#include <string_view>

#include "core/pin_types.h"

namespace solibre::pinned_places::probe {

namespace {

// The words of the spec's Refusals.
std::string_view RefusalName(Refusal refusal) {
  return refusal == Refusal::kFull ? "full" : "invalid-path";
}

// What the command line asks for.
enum class Kind { kList, kPin, kUnpin, kUsage };

Kind KindOf(std::span<const std::string_view> args) {
  if (args.size() == 1 && args[0] == "list") {
    return Kind::kList;
  }
  if (args.size() == 2 && args[0] == "pin") {
    return Kind::kPin;
  }
  if (args.size() == 2 && args[0] == "unpin") {
    return Kind::kUnpin;
  }
  return Kind::kUsage;
}

int NoService(Output &output) {
  output.Line(std::string(kNoService));
  return kExitNoService;
}

// The pin or unpin `path`: a refusal is printed, and is status 1.
int Request(ProbePins &pins, Kind kind, std::string_view path, Output &output) {
  const std::expected<bool, Refusal> done =
      kind == Kind::kPin ? pins.Pin(path) : pins.Unpin(path);
  if (!done.has_value()) {
    output.Line(std::string("refused ").append(RefusalName(done.error())));
    return kExitRefused;
  }
  // The request is sent by the wait that follows (R31).
  return pins.AwaitSynced(kWait) ? kExitOk : NoService(output);
}

}  // namespace

int RunProbe(std::span<const std::string_view> args, ProbeOpener &opener,
             Output &output) {
  const Kind kind = KindOf(args);
  if (kind == Kind::kUsage) {
    output.Line(std::string(kUsage));
    return kExitUsage;
  }
  const std::unique_ptr<ProbePins> pins = opener.Open();
  if (!pins->AwaitSynced(kWait)) {
    return NoService(output);
  }
  if (kind == Kind::kList) {
    for (const std::string &pin : pins->Pinned()) {
      output.Line(pin);
    }
    return kExitOk;
  }
  return Request(*pins, kind, args[1], output);
}

}  // namespace solibre::pinned_places::probe
