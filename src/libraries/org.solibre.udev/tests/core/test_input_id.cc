// Covers: gui-toolchain R21
//
// Capability files, and the ID_INPUT properties worked out from them. Each
// file in fixtures/input-id holds one device's capabilities and the
// properties systemd 258's input_id gives it.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "core/input_id.h"
#include "core/uevent.h"

namespace {

using solibre::udev::Bitmask;
using solibre::udev::Capabilities;
using solibre::udev::InputIdProperties;
using solibre::udev::ParseBitmask;

constexpr std::string_view kFixtures =
    "src/libraries/org.solibre.udev/tests/fixtures/input-id";

// The fewest fixtures: R21's eleven devices, and a fixture for each rule.
constexpr std::size_t kFewestFixtures = 25;

constexpr int kHex = 16;

void TestBitsOfOneWord() {
  const Bitmask mask = ParseBitmask("5\n");
  CHECK(mask.Test(0));
  CHECK(!mask.Test(1));
  CHECK(mask.Test(2));
  CHECK(!mask.Test(3));
}

void TestWordsAreMostSignificantFirst() {
  const Bitmask mask = ParseBitmask("ff 8000000000000001");
  CHECK(mask.Test(0));
  CHECK(mask.Test(63));
  CHECK(!mask.Test(64 + 8));
  CHECK(mask.Test(64));
  CHECK(mask.Test(64 + 7));
}

void TestBitsPastTheEndAreClear() {
  const Bitmask mask = ParseBitmask("1");
  CHECK(!mask.Test(64));
  CHECK(!mask.Test(100000));
}

void TestUpperCaseDigitsAreRead() {
  CHECK(ParseBitmask("A").Test(1));
  CHECK(ParseBitmask("a").Test(3));
}

void TestSeparatingSpacesAreAllowed() {
  const Bitmask mask = ParseBitmask("  1   0000000000000002 \n");
  CHECK(mask.Test(1));
  CHECK(mask.Test(64));
}

void TestAnUnreadableWordEmptiesTheMask() {
  CHECK(!ParseBitmask("1 xyz").Test(64));
  CHECK(!ParseBitmask("1 xyz").Test(0));
  CHECK(!ParseBitmask("g").Test(0));
  CHECK(!ParseBitmask("1 12345678901234567").Test(64));
  CHECK(!ParseBitmask("").Test(0));
}

void TestAWordOfSixteenDigitsIsRead() {
  CHECK(ParseBitmask("ffffffffffffffff").Test(63));
}

// One fixture: its capabilities and the properties expected of them.
struct Fixture {
  std::string name;
  Capabilities capabilities;
  std::vector<std::string> expected;
};

std::vector<std::string> Words(std::string_view text) {
  std::vector<std::string> words;
  std::size_t start = 0;
  while (start < text.size()) {
    std::size_t end = text.find(' ', start);
    if (end == std::string_view::npos) {
      end = text.size();
    }
    if (end > start) {
      words.emplace_back(text.substr(start, end - start));
    }
    start = end + 1;
  }
  return words;
}

// Sets the field of the capabilities that a line of a fixture names.
void ReadLine(std::string_view line, Fixture &fixture) {
  const std::size_t colon = line.find(": ");
  if (line.empty() || line.front() == '#' || colon == std::string_view::npos) {
    return;
  }
  const std::string_view field = line.substr(0, colon);
  const std::string_view value = line.substr(colon + 2);
  Capabilities &caps = fixture.capabilities;
  if (field == "bustype") {
    caps.bustype = static_cast<std::uint16_t>(
        std::stoul(std::string(value), nullptr, kHex));
  } else if (field == "ev") {
    caps.ev = ParseBitmask(value);
  } else if (field == "key") {
    caps.key = ParseBitmask(value);
  } else if (field == "rel") {
    caps.rel = ParseBitmask(value);
  } else if (field == "abs") {
    caps.abs = ParseBitmask(value);
  } else if (field == "sw") {
    caps.sw = ParseBitmask(value);
  } else if (field == "props") {
    caps.props = ParseBitmask(value);
  } else if (field == "expect") {
    fixture.expected = Words(value);
  }
}

std::vector<Fixture> LoadFixtures() {
  std::vector<Fixture> fixtures;
  std::error_code error;
  for (const auto &entry :
       std::filesystem::directory_iterator(kFixtures, error)) {
    Fixture fixture;
    fixture.name = entry.path().filename().string();
    std::ifstream file(entry.path());
    std::string line;
    while (std::getline(file, line)) {
      ReadLine(line, fixture);
    }
    fixtures.push_back(std::move(fixture));
  }
  std::sort(fixtures.begin(), fixtures.end(),
            [](const Fixture &left, const Fixture &right) {
              return left.name < right.name;
            });
  return fixtures;
}

void TestEveryFixtureGetsItsProperties() {
  const std::vector<Fixture> fixtures = LoadFixtures();
  CHECK(fixtures.size() >= kFewestFixtures);
  for (const Fixture &fixture : fixtures) {
    std::vector<std::string> actual;
    for (const auto &property : InputIdProperties(fixture.capabilities)) {
      CHECK(property.value == "1");
      actual.push_back(property.name);
    }
    if (actual != fixture.expected) {
      std::cout << fixture.name << ": got";
      for (const std::string &name : actual) {
        std::cout << ' ' << name;
      }
      std::cout << '\n';
    }
    CHECK(actual == fixture.expected);
  }
}

void TestNoCapabilitiesGiveOnlyIdInput() {
  const auto properties = InputIdProperties(Capabilities{});
  CHECK(properties.size() == 1);
  CHECK(properties[0].name == "ID_INPUT");
}

}  // namespace

int main() {
  TestBitsOfOneWord();
  TestWordsAreMostSignificantFirst();
  TestBitsPastTheEndAreClear();
  TestUpperCaseDigitsAreRead();
  TestSeparatingSpacesAreAllowed();
  TestAnUnreadableWordEmptiesTheMask();
  TestAWordOfSixteenDigitsIsRead();
  TestEveryFixtureGetsItsProperties();
  TestNoCapabilitiesGiveOnlyIdInput();
  return check_status();
}
