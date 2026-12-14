#include "document_session.h"

#include <cerrno>
#include <deque>
#include <expected>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/application.h>

#include "alert_window.h"
#include "browse/core/files_ports.h"
#include "documents/core/alert_texts.h"
#include "documents/core/document_ports.h"
#include "documents/core/document_state.h"
#include "file_dialog.h"
#include "file_menu.h"

namespace solibre::documents
{

DocumentSession::DocumentSession(toolkit::Application &application,
				 DocumentFiles &files,
				 files::FolderSource &folders, std::string home,
				 std::string icons, DocumentKind &kind,
				 std::string title, std::string untitled_name)
    : application_(&application), files_(&files), folders_(&folders),
      home_(std::move(home)), icons_(std::move(icons)), kind_(&kind),
      title_(std::move(title)), state_(std::move(untitled_name)),
      menu_(application,
	    { .on_new = [this] { NewDocument(); },
	      .on_open = [this] { Apply(state_.OpenWindow()); },
	      .on_close_window =
		      [this] {
			      if (const auto doc = state_.FocusedDocument()) {
				      CloseAsked(*doc);
			      }
		      },
	      .on_save =
		      [this] {
			      if (const auto doc = state_.FocusedDocument()) {
				      Save(*doc);
			      }
		      },
	      .on_save_as =
		      [this] {
			      if (const auto doc = state_.FocusedDocument()) {
				      SaveAs(*doc);
			      }
		      } })
{
}

bool DocumentSession::Start(bool opening)
{
	static_cast<void>(menu_.Build());
	application_->OnReopen([this] { Apply(state_.Reopen()); });
	application_->OnOpen([this](const std::string &path) {
		Apply(DocumentState::Open(path));
	});
	application_->OnQuit([this] {
		kind_->Quitting();
		SettleAll();
		if (state_.CanQuit()) {
			return true;
		}
		Apply(state_.Quit());
		return false;
	});
	Apply(state_.Start(opening));
	return !failed_;
}

void DocumentSession::AddUntitled()
{
	Apply(state_.New());
}

void DocumentSession::Notice(const std::string &message)
{
	Apply(state_.Notice(message));
}

void DocumentSession::SetEdited(DocId doc, bool edited)
{
	Apply(state_.Edited(doc, edited));
}

void DocumentSession::Focused(DocId doc)
{
	state_.Focused(doc);
	UpdateMenu();
}

void DocumentSession::NewDocument()
{
	if (kind_->New()) {
		Apply(state_.New());
	}
}

void DocumentSession::Settle(DocId doc)
{
	if (const auto edited = kind_->EndDrag(doc)) {
		SetEdited(doc, *edited);
	}
}

void DocumentSession::SettleAll()
{
	std::vector<DocId> docs;
	for (const Document &document : state_.Documents()) {
		docs.push_back(document.id);
	}
	for (const DocId doc : docs) {
		Settle(doc);
	}
}

void DocumentSession::CloseAsked(DocId doc)
{
	Settle(doc);
	Apply(state_.Close(doc));
}

void DocumentSession::Save(DocId doc)
{
	Settle(doc);
	Apply(state_.Save(doc));
}

void DocumentSession::SaveAs(DocId doc)
{
	Settle(doc);
	Apply(state_.SaveAs(doc));
}

// Carries out each effect, in order, and brings the menu up to date. What a
// carried effect makes the state say comes after the effects already waiting,
// so none is carried out within another.
void DocumentSession::Apply(const Effects &effects)
{
	pending_.insert(pending_.end(), effects.begin(), effects.end());
	if (draining_) {
		return;
	}
	draining_ = true;
	while (!pending_.empty()) {
		const Effect effect = std::move(pending_.front());
		pending_.pop_front();
		const Effects more = Carry(effect);
		pending_.insert(pending_.end(), more.begin(), more.end());
	}
	draining_ = false;
	kind_->Settled();
	UpdateMenu();
}

Effects DocumentSession::Carry(const Effect &effect)
{
	switch (effect.kind) {
	case Effect::Kind::kRead:
		return Read(effect.path);
	case Effect::Kind::kShowDocument:
		return ShowDocument(effect);
	case Effect::Kind::kShowSave:
		return ShowSave(effect);
	case Effect::Kind::kShowOpen:
		return ShowOpen(effect);
	case Effect::Kind::kShowAlert:
		return ShowAlert(effect);
	case Effect::Kind::kWrite:
		return Write(effect);
	default:
		Act(effect);
		return {};
	}
}

// Carries out an effect the state hears nothing of: raising, closing or
// retitling a window, or quitting.
void DocumentSession::Act(const Effect &effect)
{
	switch (effect.kind) {
	case Effect::Kind::kRaiseDocument:
		kind_->Raise(effect.doc);
		break;
	case Effect::Kind::kCloseDocument:
		kind_->Close(effect.doc);
		break;
	case Effect::Kind::kRetitle:
		kind_->Retitle(effect.doc, effect.name);
		break;
	case Effect::Kind::kCloseDialog:
		CloseDialog(effect.dialog);
		break;
	case Effect::Kind::kRaiseDialog:
		RaiseDialog(effect.dialog);
		break;
	case Effect::Kind::kQuit:
		application_->Quit(0);
		break;
	default:
		break;
	}
}

Effects DocumentSession::Read(const std::string &path)
{
	return state_.ReadDone(path, kind_->Read(path));
}

DocumentEvents DocumentSession::EventsOf(DocId doc)
{
	DocumentEvents events;
	events.close_asked = [this, doc] { CloseAsked(doc); };
	events.focused = [this, doc] { Focused(doc); };
	events.edited = [this, doc](bool edited) { SetEdited(doc, edited); };
	events.refused = [this, doc] { Apply(state_.Refused(doc)); };
	events.notice = [this](const std::string &message) { Notice(message); };
	return events;
}

// Has the kind make the document's window, holding what was just read, or
// nothing for an untitled document.
Effects DocumentSession::ShowDocument(const Effect &effect)
{
	const DocId doc = effect.doc;
	const bool untitled = effect.path.empty();
	const Shown shown =
		kind_->Show(doc, effect.name, untitled, EventsOf(doc));
	if (shown == Shown::kOpened) {
		return {};
	}
	// No window: the document goes, and the content that was too much says so.
	if (shown == Shown::kNoMemory) {
		return state_.Refused(doc);
	}
	// Only the untitled window of a start that opens nothing ends the run
	// (R22): a document's refused window, which has a file, leaves the app
	// going.
	failed_ = failed_ || untitled;
	return state_.Gone(doc);
}

FileDialog::Handlers DocumentSession::DialogHandlers(DialogId dialog)
{
	FileDialog::Handlers handlers;
	handlers.on_save = [this, dialog](const std::string &folder,
					  const std::string &name) {
		const bool taken = files_->Exists(folder, name);
		Apply(state_.SaveChosen(dialog, folder, name, taken));
	};
	handlers.on_open = [this, dialog](const std::string &path) {
		Apply(state_.OpenChosen(dialog, path));
	};
	handlers.on_escaped = [this, dialog] { Apply(state_.Escaped(dialog)); };
	handlers.on_closed = [this, dialog] { dialogs_.erase(dialog); };
	return handlers;
}

Effects DocumentSession::ShowSave(const Effect &effect)
{
	auto dialog = std::make_unique<FileDialog>(
		*application_, *folders_, home_, icons_,
		DialogHandlers(effect.dialog));
	if (!dialog->OpenSave(effect.name, effect.folder, effect.path)) {
		return state_.Escaped(effect.dialog);
	}
	dialogs_[effect.dialog] = std::move(dialog);
	return {};
}

Effects DocumentSession::ShowOpen(const Effect &effect)
{
	auto dialog = std::make_unique<FileDialog>(
		*application_, *folders_, home_, icons_,
		DialogHandlers(effect.dialog));
	if (!dialog->OpenOpen(effect.folder, effect.path)) {
		return state_.Escaped(effect.dialog);
	}
	dialogs_[effect.dialog] = std::move(dialog);
	return {};
}

Effects DocumentSession::ShowAlert(const Effect &effect)
{
	const DialogId dialog = effect.dialog;
	AlertWindow::Handlers handlers;
	handlers.on_pressed = [this, dialog](Button button) {
		Apply(state_.Pressed(dialog, button));
	};
	handlers.on_escaped = [this, dialog] { Apply(state_.Escaped(dialog)); };
	handlers.on_closed = [this, dialog] { alerts_.erase(dialog); };
	auto alert = std::make_unique<AlertWindow>(*application_,
						   std::move(handlers));
	const std::string unreadable =
		effect.alert == AlertKind::kUnreadable ?
			kind_->UnreadableText(effect.error) :
			std::string();
	const AlertText text = AlertTextOf(effect.alert, title_, effect.name,
					   effect.error, unreadable);
	if (!alert->Open(text)) {
		return state_.Escaped(dialog);
	}
	alerts_[dialog] = std::move(alert);
	return {};
}

// Writes the document's bytes as they stand, and tells the state how that
// ended.
Effects DocumentSession::Write(const Effect &effect)
{
	if (state_.Find(effect.doc) == nullptr) {
		return {};
	}
	const auto chunks = kind_->Write(effect.doc);
	if (!chunks) {
		if (chunks.error() == WriteFailure::kGone) {
			return {};
		}
		return state_.Written(effect.doc, std::unexpected(ENOMEM));
	}
	const std::expected<FileId, int> saved =
		files_->Save(effect.path, *chunks, effect.replace);
	if (saved) {
		// The bytes written are what later edits differ from.
		kind_->Saved(effect.doc);
	}
	return state_.Written(effect.doc, saved);
}

void DocumentSession::CloseDialog(DialogId dialog)
{
	if (const auto found = dialogs_.find(dialog); found != dialogs_.end()) {
		found->second->Close();
	} else if (const auto alert = alerts_.find(dialog);
		   alert != alerts_.end()) {
		alert->second->Close();
	}
}

void DocumentSession::RaiseDialog(DialogId dialog)
{
	if (const auto found = dialogs_.find(dialog); found != dialogs_.end()) {
		found->second->Raise();
	} else if (const auto alert = alerts_.find(dialog);
		   alert != alerts_.end()) {
		alert->second->Raise();
	}
}

void DocumentSession::UpdateMenu()
{
	menu_.Update(state_.Menu());
}

} // namespace solibre::documents
