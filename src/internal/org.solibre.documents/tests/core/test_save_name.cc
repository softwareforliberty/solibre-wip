// Covers: text-editor R25, Save and Open windows
//
// The Save window's name field: what it holds at first, and when Save is
// enabled.
#include "documents/core/save_name.h"

#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The sizes are the spec's own: a name is 1 to 255 bytes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace
{

using solibre::documents::JoinedPath;
using solibre::documents::SaveEnabled;
using solibre::documents::SuggestedName;
using solibre::testing::Expect;

void TestTheFieldStartsWithTheFilesName()
{
	Expect(SuggestedName("/users/user/notes.txt", "Untitled.txt") ==
	       "notes.txt");
	Expect(SuggestedName("/users/user/caf\xC3\xA9.txt", "Untitled.txt") ==
	       "caf\xC3\xA9.txt");
}

void TestAnUntitledDocumentOrABadNameStartsWithUntitledTxt()
{
	Expect(SuggestedName("", "Untitled.txt") == "Untitled.txt");
	Expect(SuggestedName("/users/user/bad-\xFF.txt", "Untitled.txt") ==
	       "Untitled.txt");
	Expect(SuggestedName("/users/user/\xC3\x28", "Untitled.txt") ==
	       "Untitled.txt");
}

void TestTheAppsOwnUntitledNameStandsInForTheDefault()
{
	Expect(SuggestedName("", "Untitled.png") == "Untitled.png");
	Expect(SuggestedName("/users/user/\xC3\x28", "Untitled.png") ==
	       "Untitled.png");
	Expect(SuggestedName("/users/user/a.png", "Untitled.png") == "a.png");
}

void TestSaveIsEnabledForAnOrdinaryName()
{
	Expect(SaveEnabled("notes.txt"));
	Expect(SaveEnabled("a"));
	Expect(SaveEnabled("Untitled.txt"));
	Expect(SaveEnabled("caf\xC3\xA9"));
	Expect(SaveEnabled("a.hidden.txt"));
	Expect(SaveEnabled(std::string(255, 'a')));
}

void TestSaveIsDisabledForNoNameOrOneOver255Bytes()
{
	Expect(!SaveEnabled(""));
	Expect(!SaveEnabled(std::string(256, 'a')));
	Expect(!SaveEnabled(std::string(128, '\xC3') +
			    std::string(128, '\xA9')));
}

void TestSaveIsDisabledForDotDotsASlashOrALeadingDot()
{
	Expect(!SaveEnabled("."));
	Expect(!SaveEnabled(".."));
	Expect(!SaveEnabled("a/b"));
	Expect(!SaveEnabled("/"));
	Expect(!SaveEnabled("a/"));
	Expect(!SaveEnabled(".hidden"));
	Expect(!SaveEnabled("..a"));
}

void TestAFileInAFolderIsTheFoldersPathAndItsName()
{
	Expect(JoinedPath("/users/user", "notes.txt") ==
	       "/users/user/notes.txt");
	Expect(JoinedPath("/users/user/", "notes.txt") ==
	       "/users/user/notes.txt");
	Expect(JoinedPath("/", "notes.txt") == "/notes.txt");
	Expect(JoinedPath("", "notes.txt") == "/notes.txt");
}

} // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main()
{
	TestTheFieldStartsWithTheFilesName();
	TestAnUntitledDocumentOrABadNameStartsWithUntitledTxt();
	TestTheAppsOwnUntitledNameStandsInForTheDefault();
	TestSaveIsEnabledForAnOrdinaryName();
	TestSaveIsDisabledForNoNameOrOneOver255Bytes();
	TestSaveIsDisabledForDotDotsASlashOrALeadingDot();
	TestAFileInAFolderIsTheFoldersPathAndItsName();
	return check_status();
}
