// Covers: file-tracking R26
//
// The recent file: `document "<path>"` nodes read in order, what is skipped
// or refused, the ten kept and the 64 KiB read, and the text written back.
#include "../../core/recent_file.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The counts are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::appframework::detail::FormatRecent;
using solibre::appframework::detail::kMostRecentFileBytes;
using solibre::appframework::detail::ParseRecent;
using solibre::testing::Expect;

using Paths = std::vector<std::string>;

void TestADocumentNodeGivesItsPath() {
  Expect(ParseRecent("document \"/users/user/a.txt\"\n") ==
         Paths{"/users/user/a.txt"});
}

void TestThePathsComeInTheOrderWritten() {
  Expect(ParseRecent("document \"/b\"\ndocument \"/a\"\n") ==
         (Paths{"/b", "/a"}));
}

void TestANodeOfAnotherNameIsSkipped() {
  Expect(ParseRecent("folder \"/x\"\ndocument \"/a\"\n") == Paths{"/a"});
}

void TestANodeWithoutOneStringArgumentIsSkipped() {
  Expect(ParseRecent("document\ndocument \"/x\" \"/y\"\ndocument 7\n"
                     "document \"/a\"\n") == Paths{"/a"});
}

void TestANodeWithAPropertyOrChildrenIsSkipped() {
  Expect(ParseRecent("document \"/x\" pinned=#true\ndocument \"/y\" {\n}\n"
                     "document \"/a\"\n") == Paths{"/a"});
}

void TestARelativePathIsSkipped() {
  Expect(ParseRecent("document \"x/y\"\ndocument \"/a\"\n") == Paths{"/a"});
}

void TestOnlyTheFirstTenAreKept() {
  std::string text;
  Paths expected;
  for (int number = 0; number < 12; ++number) {
    const std::string path = "/d" + std::to_string(number);
    text += "document \"" + path + "\"\n";
    if (number < 10) {
      expected.push_back(path);
    }
  }

  Expect(ParseRecent(text) == expected);
}

void TestTextThatIsNotKdlGivesNone() {
  Expect(ParseRecent("document \"/a\"\n\"unterminated").empty());
}

void TestTextOverSixtyFourKibGivesNone() {
  std::string text = "document \"/a\"\n";
  text.append(kMostRecentFileBytes, '\n');

  Expect(ParseRecent(text).empty());
}

void TestTextOfExactlySixtyFourKibIsRead() {
  std::string text = "document \"/a\"\n";
  text.append(kMostRecentFileBytes - text.size(), '\n');
  Expect(text.size() == kMostRecentFileBytes);

  Expect(ParseRecent(text) == Paths{"/a"});
}

void TestFormatWritesOneNodePerPath() {
  const auto text = FormatRecent({"/b", "/a"});

  Expect(text.has_value());
  Expect(ParseRecent(text.value_or("")) == (Paths{"/b", "/a"}));
}

void TestFormatKeepsAPathWithQuotesBackslashesAndNewlines() {
  const Paths paths{"/odd \"name\"\\\n.txt"};

  const auto text = FormatRecent(paths);

  Expect(text.has_value());
  Expect(ParseRecent(text.value_or("")) == paths);
}

void TestFormatOfNoPathsIsEmptyText() {
  const auto text = FormatRecent({});

  Expect(text == std::optional<std::string>(""));
}

void TestFormatRefusesAPathThatIsNotUtf8() {
  Expect(!FormatRecent({"/a\xff"}).has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestADocumentNodeGivesItsPath();
  TestThePathsComeInTheOrderWritten();
  TestANodeOfAnotherNameIsSkipped();
  TestANodeWithoutOneStringArgumentIsSkipped();
  TestANodeWithAPropertyOrChildrenIsSkipped();
  TestARelativePathIsSkipped();
  TestOnlyTheFirstTenAreKept();
  TestTextThatIsNotKdlGivesNone();
  TestTextOverSixtyFourKibGivesNone();
  TestTextOfExactlySixtyFourKibIsRead();
  TestFormatWritesOneNodePerPath();
  TestFormatKeepsAPathWithQuotesBackslashesAndNewlines();
  TestFormatOfNoPathsIsEmptyText();
  TestFormatRefusesAPathThatIsNotUtf8();
  return check_status();
}
