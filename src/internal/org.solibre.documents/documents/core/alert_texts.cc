#include "alert_texts.h"

#include <cstring>
#include <string>
#include <vector>

#include "document_state.h"

namespace solibre::documents
{

namespace
{

// The message of `kind` for the file `name`.
std::string MessageOf(AlertKind kind, const std::string &name, int error,
		      const std::string &unreadable)
{
	const std::string quoted = "\xE2\x80\x9C" + name + "\xE2\x80\x9D";
	switch (kind) {
	case AlertKind::kNotAFile:
		return quoted + " can't be opened because it isn't a file.";
	case AlertKind::kNoMemory:
		return quoted +
		       " can't be opened because there isn't enough memory.";
	case AlertKind::kUnreadable:
		return quoted + " can't be opened because " + unreadable + ".";
	case AlertKind::kOpenFailed:
		return quoted + " can't be opened: " + std::strerror(error);
	case AlertKind::kSaveFailed:
		return quoted + " couldn't be saved: " + std::strerror(error);
	case AlertKind::kReplace:
		return quoted + " already exists. Replace it?";
	case AlertKind::kSaveChanges:
		return "Save changes to " + quoted + "?";
	case AlertKind::kNotice:
		return name;
	}
	return {};
}

// The buttons of `kind`, in order, the last the default.
std::vector<ButtonSpec> ButtonsOf(AlertKind kind)
{
	switch (kind) {
	case AlertKind::kReplace:
		return { { "Cancel", Button::kCancel },
			 { "Replace", Button::kReplace } };
	case AlertKind::kSaveChanges:
		return { { "Don't Save", Button::kDontSave },
			 { "Cancel", Button::kCancel },
			 { "Save", Button::kSave } };
	case AlertKind::kNotAFile:
	case AlertKind::kNoMemory:
	case AlertKind::kUnreadable:
	case AlertKind::kOpenFailed:
	case AlertKind::kSaveFailed:
	case AlertKind::kNotice:
		break;
	}
	return { { "OK", Button::kOk } };
}

} // namespace

AlertText AlertTextOf(AlertKind kind, const std::string &title,
		      const std::string &name, int error,
		      const std::string &unreadable)
{
	return { title, MessageOf(kind, name, error, unreadable),
		 ButtonsOf(kind) };
}

} // namespace solibre::documents
