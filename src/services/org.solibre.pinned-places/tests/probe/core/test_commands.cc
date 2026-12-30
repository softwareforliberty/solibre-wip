// Covers: pinned-folders R52
//
// The probe's whole run against fakes: its command line, every line it prints
// and each exit status.
#include "probe/core/commands.h"

#include <chrono>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "core/pin_types.h"

namespace {

using solibre::pinned_places::Refusal;
using solibre::pinned_places::probe::kExitNoService;
using solibre::pinned_places::probe::kExitOk;
using solibre::pinned_places::probe::kExitRefused;
using solibre::pinned_places::probe::kExitUsage;
using solibre::pinned_places::probe::kUsage;
using solibre::pinned_places::probe::kWait;
using solibre::pinned_places::probe::Output;
using solibre::pinned_places::probe::ProbeOpener;
using solibre::pinned_places::probe::ProbePins;
using solibre::pinned_places::probe::RunProbe;

using Args = std::vector<std::string_view>;
using Lines = std::vector<std::string>;

// The fakes' members are what the tests set and read.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
class FakeOutput final : public Output {
 public:
  void Line(const std::string &text) override { lines.push_back(text); }
  Lines lines;
};

// What the commands ask of the pins, in order, and what they answer.
class FakePins final : public ProbePins {
 public:
  bool AwaitSynced(std::chrono::milliseconds wait) override {
    calls.push_back("synced " + std::to_string(wait.count()));
    const bool ends_synced = synced.empty() ? true : synced.front();
    if (!synced.empty()) {
      synced.erase(synced.begin());
    }
    return ends_synced;
  }
  std::vector<std::string> Pinned() override {
    calls.emplace_back("pinned");
    return held;
  }
  std::expected<bool, Refusal> Pin(std::string_view path) override {
    calls.push_back("pin " + std::string(path));
    return answer;
  }
  std::expected<bool, Refusal> Unpin(std::string_view path) override {
    calls.push_back("unpin " + std::string(path));
    return answer;
  }

  /// The answers of the next `AwaitSynced` calls, true when none are left.
  std::vector<bool> synced;
  Lines held = {"/a", "/b"};
  std::expected<bool, Refusal> answer = true;
  Lines calls;
};

// What the probe holds while it runs, which forwards to the fake the opener
// keeps, so that the test reads the calls after the run has ended.
class Held final : public ProbePins {
 public:
  explicit Held(FakePins &pins) : pins_(pins) {}
  bool AwaitSynced(std::chrono::milliseconds wait) override {
    // jscpd:ignore-start (a counterpart of the config service's, each bundle
    // keeping its own)
    return pins_.AwaitSynced(wait);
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
  // NOLINTNEXTLINE(cppcoreguidelines-avoid-const-or-ref-data-members)
  FakePins &pins_;
};

class FakeOpener final : public ProbeOpener {
 public:
  std::unique_ptr<ProbePins> Open() override {
    ++opened;
    return std::make_unique<Held>(*made);
  }

  /// The pins the next `Open` gives.
  std::unique_ptr<FakePins> owned = std::make_unique<FakePins>();
  FakePins *made = owned.get();
  int opened = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

struct Ran {
  int status = 0;
  Lines lines;
};

Ran Probe(const Args &args, FakeOpener &opener) {
  FakeOutput output;
  const int status = RunProbe(args, opener, output);
  return {.status = status, .lines = output.lines};
}

void TestListPrintsEachPinInOrderAndExitsZero() {
  FakeOpener opener;
  const Ran ran = Probe(Args{"list"}, opener);
  CHECK(ran.status == kExitOk);
  CHECK((ran.lines == Lines{"/a", "/b"}));
  CHECK((opener.made->calls == Lines{"synced 5000", "pinned"}));
}

void TestPinAndUnpinSendTheRequestAndWaitAgain() {
  for (const std::string_view command : {"pin", "unpin"}) {
    FakeOpener opener;
    const Ran ran = Probe(Args{command, "/x"}, opener);
    CHECK(ran.status == kExitOk);
    CHECK(ran.lines.empty());
    CHECK((opener.made->calls ==
           Lines{"synced 5000", std::string(command) + " /x", "synced 5000"}));
  }
}

void TestARefusalPrintsItsWordAndExitsOne() {
  FakeOpener full;
  full.made->answer = std::unexpected(Refusal::kFull);
  const Ran refused_full = Probe(Args{"pin", "/x"}, full);
  CHECK(refused_full.status == kExitRefused);
  CHECK((refused_full.lines == Lines{"refused full"}));

  FakeOpener invalid;
  invalid.made->answer = std::unexpected(Refusal::kInvalidPath);
  const Ran refused_path = Probe(Args{"unpin", "x"}, invalid);
  CHECK(refused_path.status == kExitRefused);
  CHECK((refused_path.lines == Lines{"refused invalid-path"}));
}

void TestAFirstWaitThatEndsUnsyncedGivesNoService() {
  for (const std::string_view command : {"list", "pin", "unpin"}) {
    FakeOpener opener;
    opener.made->synced = {false};
    const Ran ran = command == "list" ? Probe(Args{command}, opener)
                                      : Probe(Args{command, "/x"}, opener);
    CHECK(ran.status == kExitNoService);
    CHECK((ran.lines == Lines{"pinned-places-probe: no service"}));
    CHECK(opener.made->calls == Lines{"synced 5000"});
  }
}

void TestASecondWaitThatEndsUnsyncedGivesNoService() {
  FakeOpener opener;
  opener.made->synced = {true, false};
  const Ran ran = Probe(Args{"pin", "/x"}, opener);
  CHECK(ran.status == kExitNoService);
  CHECK((ran.lines == Lines{"pinned-places-probe: no service"}));
}

void TestOtherCommandLinesPrintTheUsageLineAndOpenNothing() {
  const std::vector<Args> bad = {
      {},        {"list", "/x"}, {"pin"},  {"pin", "/x", "/y"},
      {"unpin"}, {"watch"},      {"List"}, {"pin", "/x", ""},
  };
  for (const Args &args : bad) {
    FakeOpener opener;
    const Ran ran = Probe(args, opener);
    CHECK(ran.status == kExitUsage);
    CHECK((ran.lines == Lines{std::string(kUsage)}));
    CHECK(opener.opened == 0);
  }
  CHECK(kUsage == "usage: pinned-places-probe list|pin|unpin [<path>]");
}

void TestEachWaitLastsFiveSeconds() {
  CHECK(kWait == std::chrono::milliseconds(5000));
}

}  // namespace

int main() {
  TestListPrintsEachPinInOrderAndExitsZero();
  TestPinAndUnpinSendTheRequestAndWaitAgain();
  TestARefusalPrintsItsWordAndExitsOne();
  TestAFirstWaitThatEndsUnsyncedGivesNoService();
  TestASecondWaitThatEndsUnsyncedGivesNoService();
  TestOtherCommandLinesPrintTheUsageLineAndOpenNothing();
  TestEachWaitLastsFiveSeconds();
  return check_status();
}
