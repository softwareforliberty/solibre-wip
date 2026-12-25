// Covers: spreadsheet R26, R52
//
// Whether bytes are text: valid UTF-8 holding no NUL.
#include <span>
#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "solibre/app-framework/document_files.h"

namespace {

using solibre::appframework::IsText;
using solibre::testing::Expect;

bool TextOf(const std::string &bytes) {
  return IsText(std::span<const char>(bytes.data(), bytes.size()));
}

void TestValidUtf8IsText() {
  Expect(TextOf("plain, caf\xC3\xA9 and \xE2\x82\xAC and \xF0\x9F\x98\x80"));
}

void TestANulIsNotText() {
  Expect(!TextOf(std::string("a\0b", 3)));
  Expect(!TextOf(std::string(1, '\0')));
}

void TestInvalidUtf8IsNotText() {
  Expect(!TextOf("\xFF"));
  Expect(!TextOf("a\xC3"));
  Expect(!TextOf("\xC0\x80"));
  Expect(!TextOf("\xED\xA0\x80"));
}

void TestNothingIsText() { Expect(IsText({})); }

}  // namespace

int main() {
  TestValidUtf8IsText();
  TestANulIsNotText();
  TestInvalidUtf8IsNotText();
  TestNothingIsText();
  return check_status();
}
