// Covers: config-service R1, R4, R19
//
// The names a config is addressed by: an app id, a config name and a key
// name, and the text rule the strings of a config follow.
#include "core/names.h"

#include <cstddef>
#include <string>

#include "../../../../../tests/support/check.h"

// The lengths and the bytes below are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::config::IsAppId;
using solibre::config::IsConfigName;
using solibre::config::IsKeyName;
using solibre::config::IsUtf8;

// A bundle id of one label `a` repeated to `length` bytes in all, such as
// `a.aaaa`: the first label is `a`, the second the rest.
std::string AppIdOfLength(std::size_t length) {
  return "a." + std::string(length - 2, 'b');
}

void TestAnAppIdIsTwoOrMoreLabelsOfLowerCaseLettersDigitsAndInnerDashes() {
  for (const char *valid :
       {"org.example", "org.example.paint", "com.example-co.my-app", "a.b",
        "org.1.2", "io.github.some-one.tool-9", "a-b.c-d.e"}) {
    CHECK(IsAppId(valid));
  }
}

void TestAnAppIdBreaksOnAnyOtherShape() {
  for (const char *invalid : {"",
                              "org",
                              "Org.example",
                              "org.Example",
                              "org..example",
                              ".org.example",
                              "org.example.",
                              "org.-example",
                              "org.example-",
                              "org.ex--ample",
                              "org.exa_mple",
                              "org.exa mple",
                              "org/example.x",
                              "../example.x",
                              "org.example/x",
                              "org.ex.ample\n",
                              "org.caf\xc3\xa9",
                              "-org.example",
                              "org.example.paint.",
                              "org.example.PAINT"}) {
    CHECK(!IsAppId(invalid));
  }
}

void TestAnAppIdOf224BytesPassesAndOf225Fails() {
  CHECK(IsAppId(AppIdOfLength(224)));
  CHECK(!IsAppId(AppIdOfLength(225)));
  CHECK(IsAppId(AppIdOfLength(3)));
}

void TestAConfigNameIsDashedRunsOfLowerCaseLettersAndDigits() {
  for (const char *valid : {"app-settings", "a", "0", "a-b-c", "settings2",
                            "9-lives", "a1-b2-c3"}) {
    CHECK(IsConfigName(valid));
  }
  for (const char *invalid : {"", "-a", "a-", "a--b", "A", "a_b", "a.b", "a b",
                              "a/b", "..", "app-Settings", "caf\xc3\xa9"}) {
    CHECK(!IsConfigName(invalid));
  }
}

void TestAConfigNameOf64BytesPassesAndOf65Fails() {
  CHECK(IsConfigName(std::string(64, 'a')));
  CHECK(!IsConfigName(std::string(65, 'a')));
}

void TestAKeyNameStartsWithALetter() {
  for (const char *valid :
       {"color", "initial-tool", "a1", "a-1", "x", "a1-b2", "stroke-size"}) {
    CHECK(IsKeyName(valid));
  }
  for (const char *invalid :
       {"", "1a", "-a", "a-", "a--b", "A", "a_b", "a.b", "a b", "a/b",
        "colour-Name", "9", "caf\xc3\xa9"}) {
    CHECK(!IsKeyName(invalid));
  }
}

void TestAKeyNameOf64BytesPassesAndOf65Fails() {
  CHECK(IsKeyName(std::string(64, 'k')));
  CHECK(!IsKeyName(std::string(65, 'k')));
}

void TestAKeyPathIsKeyNamesJoinedByASlash() {
  using solibre::config::IsKeyPath;
  for (const char *valid :
       {"color", "initial-states/color", "a/b/c/d/e/f/g/h"}) {
    CHECK(IsKeyPath(valid));
  }
  for (const char *invalid : {"", "/", "a/", "/a", "a//b", "A/b", "a/B",
                              "a/b/c/d/e/f/g/h/i", "a/1", "../a", "a/.."}) {
    CHECK(!IsKeyPath(invalid));
  }
}

void TestPlainUtf8IsText() {
  for (const char *valid :
       {"", "plain", "caf\xc3\xa9", "\xe2\x82\xac", "\xf0\x9f\x98\x80",
        "\xc2\x80", "\xdf\xbf", "\xe0\xa0\x80", "\xef\xbf\xbf",
        "\xf0\x90\x80\x80", "\xf4\x8f\xbf\xbf", "\x7f", "\xc3\xa9x",
        "a\xc3\xa9z", "\xe2\x82\xacz", "\xf0\x9f\x98\x80z"}) {
    CHECK(IsUtf8(valid));
  }
  CHECK(IsUtf8(std::string("a\0b", 3)));
}

void TestWhatIsNotUtf8IsRefused() {
  for (const char *invalid : {"\x80",
                              "\xbf",
                              "\xc0\xaf",
                              "\xc1\xbf",
                              "\xc2",
                              "\xe0\x80\x80",
                              "\xe0\x9f\xbf",
                              "\xe2\x82",
                              "\xed\xa0\x80",
                              "\xed\xbf\xbf",
                              "\xf0\x80\x80\x80",
                              "\xf0\x8f\xbf\xbf",
                              "\xf4\x90\x80\x80",
                              "\xf5\x80\x80\x80",
                              "\xf8\x88\x80\x80\x80",
                              "\xff",
                              "\xfe",
                              "\xc2\x20",
                              "\xe2\x82\x20",
                              "\xf0\x9f\x98",
                              "a\xc3"}) {
    CHECK(!IsUtf8(invalid));
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAnAppIdIsTwoOrMoreLabelsOfLowerCaseLettersDigitsAndInnerDashes();
  TestAnAppIdBreaksOnAnyOtherShape();
  TestAnAppIdOf224BytesPassesAndOf225Fails();
  TestAConfigNameIsDashedRunsOfLowerCaseLettersAndDigits();
  TestAConfigNameOf64BytesPassesAndOf65Fails();
  TestAKeyNameStartsWithALetter();
  TestAKeyNameOf64BytesPassesAndOf65Fails();
  TestAKeyPathIsKeyNamesJoinedByASlash();
  TestPlainUtf8IsText();
  TestWhatIsNotUtf8IsRefused();
  return check_status();
}
