// Covers: text-editor R19, R22, R24, R25, R27, R28
//
// The documents' session over the whole worker, a fake kind and fake files: a
// drag ends, and its edit is applied, before Save, Save As, Close Window and a
// quit reach the state (R22); every alert carries the app's title; what the
// kind reads, shows and writes goes as the state says.
#include "documents/document_session.h"

// jscpd:ignore-start (each test names the symbols it uses)
#include <cerrno>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../applications/org.solibre.files/tests/render/fakes.h"
#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "documents/core/document_ports.h"
#include "protocol/app.h"
#include "protocol/worker.h"
// jscpd:ignore-end

namespace
{

namespace app = solibre::display::protocol::app;
namespace worker_if = solibre::display::protocol::worker;
using solibre::documents::ByteChunks;
using solibre::documents::ChunkSink;
using solibre::documents::DocId;
using solibre::documents::DocumentEvents;
using solibre::documents::DocumentFiles;
using solibre::documents::DocumentKind;
using solibre::documents::DocumentSession;
using solibre::documents::FileBytes;
using solibre::documents::FileId;
using solibre::documents::OpenResult;
using solibre::documents::ReadFailure;
using solibre::documents::Shown;
using solibre::documents::WriteFailure;
using solibre::files::testing::FakeFolders;
using solibre::files::testing::kHome;
using solibre::testing::Expect;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::Sent;
using solibre::toolkit::testing::StageOptions;
using solibre::toolkit::testing::TextNode;

const std::string kBundle = "/system/current/applications/test-app.app";
const std::string kIcons = "/system/current/applications/files.app";
const std::string kTitle = "Test App";
const std::string kNotes = kHome + "/documents/notes.test";

// Files that read as one file of a path, and keep what is saved.
class OneFile : public DocumentFiles {
    public:
	[[nodiscard]] std::expected<FileBytes, ReadFailure>
	Read(const std::string & /*path*/) override
	{
		return std::unexpected(
			ReadFailure{ ReadFailure::Kind::kNotAFile, 0 });
	}
	[[nodiscard]] std::expected<FileId, int> Save(const std::string &path,
						      const ByteChunks &chunks,
						      bool /*replace*/) override
	{
		chunks([this](std::string_view chunk) { saved += chunk; });
		saved_path = path;
		return FileId{ 1, 1 };
	}
	[[nodiscard]] bool Exists(const std::string & /*folder*/,
				  const std::string & /*name*/) override
	{
		return false;
	}

	std::string saved;
	std::string saved_path;
};

// A kind that makes no windows: it logs each call, in order, and answers as
// the test says.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
class FakeKind : public DocumentKind {
    public:
	[[nodiscard]] OpenResult Read(const std::string &path) override
	{
		log.push_back("Read:" + path);
		return read_result;
	}
	[[nodiscard]] Shown Show(DocId doc, const std::string &title,
				 bool untitled, DocumentEvents given) override
	{
		log.push_back("Show:" + std::to_string(doc) + ":" + title +
			      (untitled ? ":untitled" : ":file"));
		if (shown == Shown::kOpened) {
			events[doc] = std::move(given);
		}
		return shown;
	}
	void Raise(DocId doc) override
	{
		log.push_back("Raise:" + std::to_string(doc));
	}
	void Retitle(DocId doc, const std::string &title) override
	{
		log.push_back("Retitle:" + std::to_string(doc) + ":" + title);
	}
	void Close(DocId doc) override
	{
		log.push_back("Close:" + std::to_string(doc));
	}
	[[nodiscard]] std::expected<ByteChunks, WriteFailure>
	Write(DocId doc) override
	{
		log.push_back("Write:" + std::to_string(doc));
		if (write_failure) {
			return std::unexpected(*write_failure);
		}
		return ByteChunks([](const ChunkSink &sink) { sink("bytes"); });
	}
	void Saved(DocId doc) override
	{
		log.push_back("Saved:" + std::to_string(doc));
	}
	[[nodiscard]] std::optional<bool> EndDrag(DocId doc) override
	{
		log.push_back("EndDrag:" + std::to_string(doc));
		return drag_edited;
	}
	[[nodiscard]] bool New() override
	{
		log.push_back("New");
		return new_now;
	}
	void Quitting() override
	{
		log.push_back("Quitting");
	}
	void Settled() override
	{
	}
	[[nodiscard]] std::string UnreadableText(int reason) override
	{
		return "it is odd " + std::to_string(reason);
	}

	std::vector<std::string> log;
	std::map<DocId, DocumentEvents> events;
	OpenResult read_result = solibre::documents::Opened{ FileId{ 1, 7 } };
	Shown shown = Shown::kOpened;
	std::optional<WriteFailure> write_failure;
	std::optional<bool> drag_edited;
	bool new_now = true;
};

struct Rig : JoinedRig {
	Rig()
	    : JoinedRig(StageOptions{ 1, false, kBundle, 1280, 720 }),
	      session(joined.application, files, folders, kHome, kIcons, kind,
		      kTitle, "Untitled.test")
	{
		folders.Set(kHome, {});
		joined.loop->WhenIdle([this] { return Worker().Settle(); });
	}

	OneFile files;
	FakeFolders folders;
	FakeKind kind;
	DocumentSession session;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

std::vector<std::string> Titles(const Rig &rig)
{
	std::vector<std::string> titles;
	for (const auto &create : Sent<app::CreateWindow>(rig)) {
		titles.push_back(create.title);
	}
	return titles;
}

// Where `entry` is in the kind's log, or the log's size.
std::size_t At(const Rig &rig, const std::string &entry)
{
	const auto &log = rig.kind.log;
	for (std::size_t at = 0; at < log.size(); ++at) {
		if (log.at(at) == entry) {
			return at;
		}
	}
	return log.size();
}

bool Logged(const Rig &rig, const std::string &entry)
{
	return At(rig, entry) < rig.kind.log.size();
}

void Pick(Rig &rig, const std::string &title)
{
	app::SetMenu menu;
	for (const auto &message : rig.Loop().Sent()) {
		if (const auto *set = std::get_if<app::SetMenu>(&message)) {
			menu = *set;
		}
	}
	for (const auto &item : menu.items) {
		if (item.title == title) {
			Expect(rig.Worker()
				       .Core()
				       .OnCore(worker_if::Picked{ item.item })
				       .has_value());
			return;
		}
	}
	Expect(false);
}

// Starts the session with one untitled document the kind shows, which has the
// focus, and whose drag, if any, ends edited as `drag_edited` says.
void StartWithADocument(Rig &rig, std::optional<bool> drag_edited)
{
	rig.kind.drag_edited = drag_edited;
	Expect(rig.session.Start(false));
	Expect(Logged(rig, "Show:1:Untitled:untitled"));
	rig.kind.events.at(1).focused();
}

// Covers: image-editor R17: a start with nothing to open adds an untitled
// document and has the kind show it, without asking the kind's New; the File
// menu is made.
void TestAStartAsksTheKindForAnUntitledDocument()
{
	Rig rig;
	Expect(rig.session.Start(false));

	rig.RunWithNothingRejected();

	Expect(rig.kind.log ==
	       (std::vector<std::string>{ "Show:1:Untitled:untitled" }));
	Expect(!Sent<app::SetMenu>(rig).empty());
}

// Covers: text-editor R19: a kind that shows its own window for New has the
// session add its document later, when it says.
void TestAKindThatShowsItsOwnNewWindowAddsTheDocumentLater()
{
	Rig rig;
	rig.kind.new_now = false;
	Expect(rig.session.Start(false));
	Expect(!Logged(rig, "New"));
	rig.Loop().Then([&rig] { Pick(rig, "New"); });
	rig.Loop().Then([&rig] {
		Expect(Logged(rig, "New"));
		Expect(!Logged(rig, "Show:2:Untitled 2:untitled"));
		rig.session.AddUntitled();
		Expect(Logged(rig, "Show:2:Untitled 2:untitled"));
	});

	rig.RunWithNothingRejected();
}

// Covers: image-editor R50: a notice shows an alert titled with the app's
// title and keeps every document; the kind is asked nothing and told to close
// nothing.
void TestANoticeKeepsEveryDocument()
{
	Rig rig;
	StartWithADocument(rig, false);
	const auto before = rig.kind.log;

	rig.kind.events.at(1).notice("Nothing to draw with.");
	rig.Loop().Then([&rig, before] {
		Expect(rig.kind.log == before);
		Expect(TextNode(rig.Loop(), "Nothing to draw with.") != 0);
		Expect(!Titles(rig).empty() && Titles(rig).back() == kTitle);
	});
	rig.RunWithNothingRejected();
}

// Covers: text-editor R22: Close Window ends the drag, and applies its edit,
// before the state hears the command: an edit the drag made asks to save.
void TestAnEndedDragIsAppliedBeforeCloseWindowReachesTheState()
{
	Rig rig;
	StartWithADocument(rig, true);
	rig.Loop().Then([&rig] { Pick(rig, "Close Window"); });
	rig.Loop().Then([&rig] {
		Expect(At(rig, "EndDrag:1") <
		       At(rig, "Retitle:1:Untitled \xE2\x80\x94 Edited"));
		Expect(!Logged(rig, "Close:1"));
		Expect(TextNode(
			       rig.Loop(),
			       "Save changes to \xE2\x80\x9CUntitled\xE2\x80\x9D?") !=
		       0);
		Expect(!Titles(rig).empty() && Titles(rig).back() == kTitle);
	});

	rig.RunWithNothingRejected();
}

// Covers: text-editor R22: with no edit, Close Window closes at once, after the
// drag is ended.
void TestCloseWindowAfterANoEditDragClosesTheDocument()
{
	Rig rig;
	StartWithADocument(rig, false);
	rig.Loop().Then([&rig] { Pick(rig, "Close Window"); });
	rig.Loop().Then(
		[&rig] { Expect(At(rig, "EndDrag:1") < At(rig, "Close:1")); });

	rig.RunWithNothingRejected();
}

// Covers: text-editor R22: the close button asks the same way.
void TestTheCloseButtonEndsTheDragFirst()
{
	Rig rig;
	StartWithADocument(rig, true);
	rig.Loop().Then([&rig] {
		rig.kind.events.at(1).close_asked();
		Expect(At(rig, "EndDrag:1") <
		       At(rig, "Retitle:1:Untitled \xE2\x80\x94 Edited"));
		Expect(!Logged(rig, "Close:1"));
	});

	rig.RunWithNothingRejected();
}

// Covers: text-editor R22, R24: Save ends the drag before the write.
void TestSaveEndsTheDragBeforeTheWrite()
{
	Rig rig;
	rig.files.saved.clear();
	Expect(rig.session.Start(true));
	rig.Loop().Then([&rig] {
		Expect(rig.Worker()
			       .Core()
			       .OnCore(worker_if::Open{ kNotes })
			       .has_value());
	});
	rig.Loop().Then([&rig] {
		Expect(Logged(rig, "Show:1:notes.test:file"));
		rig.kind.events.at(1).focused();
		Pick(rig, "Save");
	});
	rig.Loop().Then([&rig] {
		Expect(At(rig, "EndDrag:1") < At(rig, "Write:1"));
		Expect(At(rig, "Write:1") < At(rig, "Saved:1"));
		Expect(rig.files.saved == "bytes");
		Expect(rig.files.saved_path == kNotes);
	});

	rig.RunWithNothingRejected();
}

// Covers: text-editor R22, R25: Save As ends the drag before its window.
void TestSaveAsEndsTheDragBeforeItsWindow()
{
	Rig rig;
	StartWithADocument(rig, std::nullopt);
	rig.Loop().Then([&rig] { Pick(rig, "Save As\xE2\x80\xA6"); });
	rig.Loop().Then([&rig] { Expect(Logged(rig, "EndDrag:1")); });
	rig.Loop().Then([&rig] { Expect(Titles(rig).size() == 1); });

	rig.RunWithNothingRejected();
}

// Covers: text-editor R22, R28: a quit tells the kind first, ends the drag of
// every document, and applies its edit before the state counts what is edited.
void TestAQuitTellsTheKindThenEndsEachDragBeforeTheStateHearsIt()
{
	Rig rig;
	StartWithADocument(rig, true);
	rig.Loop().Then([&rig] {
		Expect(rig.Worker()
			       .Core()
			       .OnCore(worker_if::Quit{})
			       .has_value());
	});
	rig.Loop().Then([&rig] {
		Expect(At(rig, "Quitting") < At(rig, "EndDrag:1"));
		Expect(At(rig, "EndDrag:1") <
		       At(rig, "Retitle:1:Untitled \xE2\x80\x94 Edited"));
	});
	rig.Loop().Then([&rig] {
		Expect(TextNode(
			       rig.Loop(),
			       "Save changes to \xE2\x80\x9CUntitled\xE2\x80\x9D?") !=
		       0);
		Expect(!Titles(rig).empty() && Titles(rig).back() == kTitle);
	});

	rig.RunWithNothingRejected();
}

// Covers: text-editor R28: a quit with nothing edited quits at once.
void TestAQuitWithNothingEditedQuits()
{
	Rig rig;
	StartWithADocument(rig, false);
	rig.Loop().Then([&rig] {
		Expect(rig.Worker()
			       .Core()
			       .OnCore(worker_if::Quit{})
			       .has_value());
	});

	Expect(rig.Run() == 0);
	Expect(Logged(rig, "Quitting"));
}

// Covers: text-editor R20: an edit the window tells the session retitles it.
void TestAnEditTheWindowTellsRetitlesTheDocument()
{
	Rig rig;
	StartWithADocument(rig, std::nullopt);
	rig.Loop().Then([&rig] {
		rig.kind.events.at(1).edited(true);
		Expect(Logged(rig, "Retitle:1:Untitled \xE2\x80\x94 Edited"));
		rig.session.SetEdited(1, false);
		Expect(Logged(rig, "Retitle:1:Untitled"));
	});

	rig.RunWithNothingRejected();
}

// Covers: text-editor R27: a file the kind can't use shows an alert, titled
// with the app's title, that says the kind's reason.
void TestAnUnreadableFileShowsTheKindsReasonTitledWithTheApp()
{
	Rig rig;
	rig.kind.read_result = solibre::documents::Unreadable{ 3 };
	Expect(rig.session.Start(true));
	rig.Loop().Then([&rig] {
		Expect(rig.Worker()
			       .Core()
			       .OnCore(worker_if::Open{ kNotes })
			       .has_value());
	});
	rig.Loop().Then([&rig] {
		Expect(Titles(rig) == std::vector<std::string>{ kTitle });
		Expect(TextNode(rig.Loop(),
				"\xE2\x80\x9C"
				"notes.test\xE2\x80\x9D can't be opened "
				"because it is odd 3.") != 0);
	});

	rig.RunWithNothingRejected();
}

// Covers: text-editor R27: a file that is open is raised, not read again into
// a second window.
void TestAFileAlreadyOpenIsRaised()
{
	Rig rig;
	Expect(rig.session.Start(true));
	rig.Loop().Then([&rig] {
		Expect(rig.Worker()
			       .Core()
			       .OnCore(worker_if::Open{ kNotes })
			       .has_value());
		Expect(rig.Worker()
			       .Core()
			       .OnCore(worker_if::Open{ kNotes })
			       .has_value());
	});
	rig.Loop().Then([&rig] { Expect(Logged(rig, "Raise:1")); });

	rig.RunWithNothingRejected();
}

// Covers: text-editor R22: a document the kind can't hold in memory is
// refused, closed and said so, titled with the app's title.
void TestADocumentTooBigShowsNoMemoryTitledWithTheApp()
{
	Rig rig;
	rig.kind.shown = Shown::kNoMemory;
	Expect(rig.session.Start(true));
	rig.Loop().Then([&rig] {
		Expect(rig.Worker()
			       .Core()
			       .OnCore(worker_if::Open{ kNotes })
			       .has_value());
	});
	rig.Loop().Then([&rig] {
		Expect(Titles(rig) == std::vector<std::string>{ kTitle });
	});

	rig.RunWithNothingRejected();
}

// Covers: text-editor R19, R22: a refused untitled window fails the start.
void TestARefusedUntitledWindowFailsTheStart()
{
	Rig rig;
	rig.kind.shown = Shown::kRefused;
	Expect(!rig.session.Start(false));
}

// Covers: text-editor R24: bytes the kind can't make end the write as a
// failure, an alert titled with the app's title.
void TestBytesTheKindCantMakeShowASaveFailureAlert()
{
	Rig rig;
	rig.kind.write_failure = WriteFailure::kNoMemory;
	Expect(rig.session.Start(true));
	rig.Loop().Then([&rig] {
		Expect(rig.Worker()
			       .Core()
			       .OnCore(worker_if::Open{ kNotes })
			       .has_value());
	});
	rig.Loop().Then([&rig] {
		rig.kind.events.at(1).focused();
		Pick(rig, "Save");
		Expect(!Logged(rig, "Saved:1"));
	});
	rig.Loop().Then([&rig] {
		Expect(Titles(rig) == std::vector<std::string>{ kTitle });
	});

	rig.RunWithNothingRejected();
}

// Covers: text-editor R24: a document the kind has no window for writes
// nothing.
void TestADocumentWithNoWindowWritesNothing()
{
	Rig rig;
	rig.kind.write_failure = WriteFailure::kGone;
	Expect(rig.session.Start(true));
	rig.Loop().Then([&rig] {
		Expect(rig.Worker()
			       .Core()
			       .OnCore(worker_if::Open{ kNotes })
			       .has_value());
	});
	rig.Loop().Then([&rig] {
		rig.kind.events.at(1).focused();
		Pick(rig, "Save");
	});
	rig.Loop().Then([&rig] {
		Expect(rig.files.saved_path.empty());
		Expect(Titles(rig).empty());
	});

	rig.RunWithNothingRejected();
}

} // namespace

int main()
{
	TestAStartAsksTheKindForAnUntitledDocument();
	TestAKindThatShowsItsOwnNewWindowAddsTheDocumentLater();
	TestANoticeKeepsEveryDocument();
	TestAnEndedDragIsAppliedBeforeCloseWindowReachesTheState();
	TestCloseWindowAfterANoEditDragClosesTheDocument();
	TestTheCloseButtonEndsTheDragFirst();
	TestSaveEndsTheDragBeforeTheWrite();
	TestSaveAsEndsTheDragBeforeItsWindow();
	TestAQuitTellsTheKindThenEndsEachDragBeforeTheStateHearsIt();
	TestAQuitWithNothingEditedQuits();
	TestAnEditTheWindowTellsRetitlesTheDocument();
	TestAnUnreadableFileShowsTheKindsReasonTitledWithTheApp();
	TestAFileAlreadyOpenIsRaised();
	TestADocumentTooBigShowsNoMemoryTitledWithTheApp();
	TestARefusedUntitledWindowFailsTheStart();
	TestBytesTheKindCantMakeShowASaveFailureAlert();
	TestADocumentWithNoWindowWritesNothing();
	return check_status();
}
