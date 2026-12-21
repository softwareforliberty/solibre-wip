// Covers: files-app R3, R5, R7, R11
//
// The rules a name must keep, in the order Messages gives them, and the
// numbered names that New Folder, Move to Trash and Duplicate make.
#include <solibre/file-operations/entry_names.h>

#include <set>
#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The limits and the counts are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::fileoperations::kMostNameBytes;
using solibre::fileoperations::kMostTrashNameBytes;
using solibre::fileoperations::NameRule;
using solibre::fileoperations::NumberedName;
using solibre::fileoperations::ShapeRule;
using solibre::fileoperations::TrashName;
using solibre::testing::Expect;

using Names = std::set<std::string>;

// A test that names the entries a folder holds.
auto Holding(const Names &names) {
  return [&names](const std::string &name) { return names.contains(name); };
}

void TestAnEmptyNameBreaksTheFirstRule() {
  Expect(ShapeRule("") == NameRule::kEmpty);
}

void TestASlashBreaksTheSecondRuleBeforeTheLaterOnes() {
  Expect(ShapeRule("a/b") == NameRule::kSlash);
  Expect(ShapeRule("/") == NameRule::kSlash);
  Expect(ShapeRule(std::string(300, '/')) == NameRule::kSlash);
}

void TestDotAndDotDotBreakTheThirdRule() {
  Expect(ShapeRule(".") == NameRule::kDot);
  Expect(ShapeRule("..") == NameRule::kDot);
  Expect(!ShapeRule("..."));
  Expect(!ShapeRule(".hidden"));
}

void TestMoreThan255BytesBreaksTheFourthRule() {
  Expect(!ShapeRule(std::string(kMostNameBytes, 'a')));
  Expect(ShapeRule(std::string(kMostNameBytes + 1, 'a')) == NameRule::kTooLong);
  // Bytes count, not characters: 128 two-byte characters are 256 bytes.
  std::string wide;
  for (int each = 0; each < 128; ++each) {
    wide += "é";
  }
  Expect(ShapeRule(wide) == NameRule::kTooLong);
}

void TestAnOrdinaryNameBreaksNoRule() {
  Expect(!ShapeRule("notes.txt"));
  Expect(!ShapeRule("a b"));
  Expect(!ShapeRule("é"));
}

void TestAFreeNameIsItsOwnNumberedName() {
  const Names none;

  Expect(NumberedName("untitled folder", true, "", kMostNameBytes,
                      Holding(none)) == "untitled folder");
}

void TestATakenNameGetsTheLowestNumberFromTwo() {
  Names taken{"untitled folder"};
  Expect(NumberedName("untitled folder", true, "", kMostNameBytes,
                      Holding(taken)) == "untitled folder 2");

  taken.insert("untitled folder 2");
  taken.insert("untitled folder 4");
  Expect(NumberedName("untitled folder", true, "", kMostNameBytes,
                      Holding(taken)) == "untitled folder 3");
}

void TestADocumentKeepsItsExtensionAfterTheNumber() {
  const Names taken{"notes.txt"};

  Expect(NumberedName("notes.txt", false, "", kMostNameBytes, Holding(taken)) ==
         "notes 2.txt");
}

void TestACopyAddsTheWordToTheNameLessItsExtension() {
  Names taken;
  Expect(NumberedName("notes.txt", false, " copy", kMostNameBytes,
                      Holding(taken)) == "notes copy.txt");

  taken.insert("notes copy.txt");
  Expect(NumberedName("notes.txt", false, " copy", kMostNameBytes,
                      Holding(taken)) == "notes copy 2.txt");
  Expect(NumberedName("Photos", true, " copy", kMostNameBytes,
                      Holding(taken)) == "Photos copy");
}

void TestOnlyTheLastDotNotAtTheStartIsAnExtension() {
  const Names none;

  Expect(NumberedName("archive.tar.gz", false, " copy", kMostNameBytes,
                      Holding(none)) == "archive.tar copy.gz");
  Expect(NumberedName(".bashrc", false, " copy", kMostNameBytes,
                      Holding(none)) == ".bashrc copy");
  Expect(NumberedName("trailing.", false, " copy", kMostNameBytes,
                      Holding(none)) == "trailing copy.");
}

void TestAFolderHasNoExtension() {
  const Names none;

  Expect(NumberedName("v1.2", true, " copy", kMostNameBytes, Holding(none)) ==
         "v1.2 copy");
}

void TestALongNameIsCutToLeaveRoomForItsNumberAndExtension() {
  const std::string name = std::string(251, 'a') + ".txt";
  Names taken;

  const std::string cut =
      NumberedName(name, false, "", kMostTrashNameBytes, Holding(taken));

  Expect(cut == std::string(247, 'a') + ".txt");
  taken.insert(cut);
  Expect(NumberedName(name, false, "", kMostTrashNameBytes, Holding(taken)) ==
         std::string(245, 'a') + " 2.txt");
}

// Covers: files-app R7: an extension too long to leave room for the number is
// cut with the name, so the Trash name still fits.
void TestAnExtensionThatLeavesNoRoomIsCutWithTheName() {
  const Names none;
  const std::string name = "x." + std::string(253, 'a');

  const std::string cut = TrashName(name, false, Holding(none));

  Expect(cut.size() == kMostTrashNameBytes);
  Expect(name.starts_with(cut));
  const Names taken{cut};
  const std::string numbered = TrashName(name, false, Holding(taken));
  Expect(numbered.size() <= kMostTrashNameBytes);
  Expect(numbered != cut);
}

// Covers: files-app R7: an extension that would leave no room for a stem byte
// is cut with the name, not made the whole Trash name, a hidden one.
void TestAnExtensionThatFillsTheRoomIsCutWithTheName() {
  const Names none;
  const std::string name = "x." + std::string(250, 'a');

  const std::string cut = TrashName(name, false, Holding(none));

  Expect(cut == name.substr(0, kMostTrashNameBytes));
  Expect(cut.starts_with("x."));
}

// Covers: files-app R7
void TestAnExtensionThatLeavesOneByteForTheStemIsKept() {
  const Names none;
  const std::string name = "x" + std::string(1, '.') + std::string(249, 'a');
  Names taken;

  Expect(name.size() == 251);
  Expect(TrashName(name, false, Holding(none)) == name);
  taken.insert(name);
  // With " 2" there is no room for the extension, which is cut with the name.
  Expect(TrashName(name, false, Holding(taken)) ==
         name.substr(0, kMostTrashNameBytes - 2) + " 2");
}

// Covers: files-app R5
void TestACopyOfAVeryLongNameLeavesRoomForTheWordAndTheCut() {
  const Names none;

  Expect(NumberedName(std::string(255, 'a'), false, " copy", kMostNameBytes,
                      Holding(none)) == std::string(250, 'a') + " copy");
}

// Covers: files-app R5
void TestAnAddedTextThatFillsTheRoomLeavesNoStemEvenOfBadBytes() {
  const Names none;
  const std::string added(10, 'c');

  Expect(NumberedName("\x80\x80z", true, added, 10, Holding(none)) == added);
}

void TestACutNeverSplitsACharacter() {
  const Names none;
  std::string name;
  for (int each = 0; each < 130; ++each) {
    name += "é";
  }

  const std::string cut =
      NumberedName(name, false, "", kMostTrashNameBytes, Holding(none));

  // 125 two-byte characters fill 250 of the 251 bytes.
  Expect(cut.size() == 250);
  Expect(cut.starts_with("éé"));
}

void TestANameTakenForEverNumbersWithoutEnding() {
  const auto always = [](const std::string &) { return true; };

  const std::string name = NumberedName("a", true, "", kMostNameBytes, always);

  // 100,000 numbers are tried, the last of them kept.
  Expect(name == "a 100000");
}

void TestATrashNameIsCutTo251Bytes() {
  const Names none;
  const std::string name(255, 'b');

  Expect(TrashName(name, false, Holding(none)) == std::string(251, 'b'));
  Expect(TrashName("report.pdf", false, Holding(none)) == "report.pdf");
}

void TestATrashNameTakenGetsANumber() {
  const Names taken{"report.pdf"};

  Expect(TrashName("report.pdf", false, Holding(taken)) == "report 2.pdf");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAnEmptyNameBreaksTheFirstRule();
  TestASlashBreaksTheSecondRuleBeforeTheLaterOnes();
  TestDotAndDotDotBreakTheThirdRule();
  TestMoreThan255BytesBreaksTheFourthRule();
  TestAnOrdinaryNameBreaksNoRule();
  TestAFreeNameIsItsOwnNumberedName();
  TestATakenNameGetsTheLowestNumberFromTwo();
  TestADocumentKeepsItsExtensionAfterTheNumber();
  TestACopyAddsTheWordToTheNameLessItsExtension();
  TestOnlyTheLastDotNotAtTheStartIsAnExtension();
  TestAFolderHasNoExtension();
  TestALongNameIsCutToLeaveRoomForItsNumberAndExtension();
  TestAnExtensionThatLeavesNoRoomIsCutWithTheName();
  TestAnExtensionThatFillsTheRoomIsCutWithTheName();
  TestAnExtensionThatLeavesOneByteForTheStemIsKept();
  TestACopyOfAVeryLongNameLeavesRoomForTheWordAndTheCut();
  TestAnAddedTextThatFillsTheRoomLeavesNoStemEvenOfBadBytes();
  TestACutNeverSplitsACharacter();
  TestANameTakenForEverNumbersWithoutEnding();
  TestATrashNameIsCutTo251Bytes();
  TestATrashNameTakenGetsANumber();
  return check_status();
}
