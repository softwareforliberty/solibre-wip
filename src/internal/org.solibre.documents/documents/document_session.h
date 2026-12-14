// The documents of an app (text-editor R19 to R29): its state, the File menu,
// the Save, Open and alert windows and the files it reads and writes, wired
// together. The state decides; this carries out each effect it gives, and the
// app's `DocumentKind` makes and holds the document windows.
#ifndef SOLIBRE_DOCUMENTS_DOCUMENT_SESSION_H_
#define SOLIBRE_DOCUMENTS_DOCUMENT_SESSION_H_

#include <cstdint>
#include <deque>
#include <expected>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>

#include <solibre/toolkit/application.h>

#include "alert_window.h"
#include "browse/core/files_ports.h"
#include "documents/core/document_ports.h"
#include "documents/core/document_state.h"
#include "file_dialog.h"
#include "file_menu.h"

namespace solibre::documents
{

/// What a document's window tells the session. Each runs on the thread of the
/// event loop, and none after the kind has closed the window.
struct DocumentEvents {
	/// The window's close button, or Super+W: closing it was asked.
	std::function<void()> close_asked;
	/// The window has the keyboard focus.
	std::function<void()> focused;
	/// Whether the document now differs from what is saved.
	std::function<void(bool edited)> edited;
	/// The worker refused the window's content: no memory for it.
	std::function<void()> refused;
	/// The window has `message` to tell, which changes no document.
	std::function<void(const std::string &message)> notice;
};

/// How `DocumentKind::Show` ended.
enum class Shown : std::uint8_t {
	kOpened,   ///< The window is there.
	kNoMemory, ///< The display took the window, but the content wouldn't fit.
	kRefused, ///< The display refused the window.
};

/// Why a document's bytes can't be given to write.
enum class WriteFailure : std::uint8_t {
	kGone,	   ///< The document has no window any more: nothing is written.
	kNoMemory, ///< The bytes can't be made: the write ends as a failure.
};

/// What an app does for its documents: the one thing the session leaves to it.
/// Each call that names a document whose window is gone does nothing.
class DocumentKind {
    public:
	DocumentKind() = default;
	DocumentKind(const DocumentKind &) = delete;
	DocumentKind &operator=(const DocumentKind &) = delete;
	DocumentKind(DocumentKind &&) = delete;
	DocumentKind &operator=(DocumentKind &&) = delete;
	virtual ~DocumentKind() = default;

	/// Reads and decodes the file at `path`, keeping what it decoded until
	/// `Show` makes the window of that document or `Settled` says it won't.
	[[nodiscard]] virtual OpenResult Read(const std::string &path) = 0;
	/// Makes `doc`'s window, titled `title`, holding what `Read` kept, or
	/// nothing for an `untitled` document, which has no file. Its handlers are
	/// `events`.
	[[nodiscard]] virtual Shown Show(DocId doc, const std::string &title,
					 bool untitled,
					 DocumentEvents events) = 0;
	/// Raises `doc`'s window and gives it the focus.
	virtual void Raise(DocId doc) = 0;
	/// Sets `doc`'s window's title.
	virtual void Retitle(DocId doc, const std::string &title) = 0;
	/// Closes `doc`'s window.
	virtual void Close(DocId doc) = 0;
	/// The bytes of `doc` as they stand, a chunk at a time, for the session to
	/// write; `Saved` follows when they were written.
	[[nodiscard]] virtual std::expected<ByteChunks, WriteFailure>
	Write(DocId doc) = 0;
	/// The bytes `Write` gave are now what is saved of `doc`.
	virtual void Saved(DocId doc) = 0;
	/// A drag in `doc`'s window ends, if one is on (R22): what it gives is
	/// edited or not as the session says it, or nothing when that is as it was.
	/// The session applies the answer itself, so a kind never calls into the
	/// session during a command.
	[[nodiscard]] virtual std::optional<bool> EndDrag(DocId doc) = 0;
	/// File ▸ New only: the start and `reopen` add their untitled document
	/// without asking. True when the session adds an untitled
	/// document now; false when the kind shows its own window and calls
	/// `DocumentSession::AddUntitled` once that is answered.
	[[nodiscard]] virtual bool New() = 0;
	/// A quit begins, before any alert: the kind ends what it has open apart
	/// from documents.
	virtual void Quitting() = 0;
	/// Every effect of a command has been carried out: what `Read` kept, and no
	/// window took, goes.
	virtual void Settled() = 0;
	/// Why `reason`, an `Unreadable` the kind gave, is, as a clause that follows
	/// "can't be opened because" in the alert and has no full stop.
	[[nodiscard]] virtual std::string UnreadableText(int reason) = 0;
};

/// The documents of an app, run against the toolkit.
class DocumentSession {
    public:
	/// A session over a connected `application`, reading and writing through
	/// `files`, whose dialogs show the folders below `home` as `folders` reads
	/// them, with the icons of the folder `icons`. Its windows are titled
	/// `title`; a Save window suggests `untitled_name` for a document with no
	/// file. The five outlive it, `kind` included.
	DocumentSession(toolkit::Application &application, DocumentFiles &files,
			files::FolderSource &folders, std::string home,
			std::string icons, DocumentKind &kind,
			std::string title, std::string untitled_name);
	DocumentSession(const DocumentSession &) = delete;
	DocumentSession &operator=(const DocumentSession &) = delete;
	DocumentSession(DocumentSession &&) = delete;
	DocumentSession &operator=(DocumentSession &&) = delete;
	~DocumentSession() = default;

	/// Makes the File menu, hears `open`, `reopen` and `quit`, and starts as
	/// R19 says: `opening` is whether the app was started to open a document.
	/// False when the first window can't be made.
	[[nodiscard]] bool Start(bool opening);
	/// Adds an untitled document: its window is shown by the kind.
	void AddUntitled();
	/// Tells `message` in an OK alert that changes no document. Never call it
	/// from within a `DocumentKind` call: a pointer event or a handler of
	/// the kind's own windows only.
	void Notice(const std::string &message);
	/// Whether `doc`'s content differs from what is saved: its title follows.
	void SetEdited(DocId doc, bool edited);
	/// `doc`'s window has the keyboard focus.
	void Focused(DocId doc);

    private:
	void Apply(const Effects &effects);
	// Carries out one effect, and gives what the state says of it.
	[[nodiscard]] Effects Carry(const Effect &effect);
	[[nodiscard]] Effects Read(const std::string &path);
	[[nodiscard]] Effects ShowDocument(const Effect &effect);
	[[nodiscard]] Effects ShowSave(const Effect &effect);
	[[nodiscard]] Effects ShowOpen(const Effect &effect);
	[[nodiscard]] Effects ShowAlert(const Effect &effect);
	[[nodiscard]] Effects Write(const Effect &effect);
	void Act(const Effect &effect);
	void CloseDialog(DialogId dialog);
	void RaiseDialog(DialogId dialog);
	void UpdateMenu();
	[[nodiscard]] FileDialog::Handlers DialogHandlers(DialogId dialog);
	[[nodiscard]] DocumentEvents EventsOf(DocId doc);
	// A new untitled document, when the kind says to make one at once.
	void NewDocument();
	// Ends a drag in `doc`, and applies what that did to its Edited, before
	// the command that acts on `doc` reaches the state (R22).
	void Settle(DocId doc);
	void SettleAll();
	void CloseAsked(DocId doc);
	void Save(DocId doc);
	void SaveAs(DocId doc);

	toolkit::Application *application_;
	DocumentFiles *files_;
	files::FolderSource *folders_;
	std::string home_;
	std::string icons_;
	DocumentKind *kind_;
	std::string title_;
	DocumentState state_;
	FileMenu menu_;
	std::map<DialogId, std::unique_ptr<FileDialog>> dialogs_;
	std::map<DialogId, std::unique_ptr<AlertWindow>> alerts_;
	// The effects waiting to be carried out, and whether they are being.
	std::deque<Effect> pending_;
	bool draining_ = false;
	// Whether a window that had to be made could not be.
	bool failed_ = false;
};

} // namespace solibre::documents

#endif // SOLIBRE_DOCUMENTS_DOCUMENT_SESSION_H_
