#include "texts.h"

// jscpd:ignore-start (a file names the headers it uses, as the include check
// asks)
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <solibre/file-operations/entry_names.h>
#include <solibre/file-operations/entry_texts.h>
#include <solibre/file-operations/failure.h>
#include <solibre/file-operations/path_text.h>
#include <solibre/file-operations/ports.h>

#include <solibre/file-chooser/go_to.h>
#include <solibre/file-chooser/sidebar.h>
#include "pins.h"
// jscpd:ignore-end

namespace solibre::files {

namespace {

// The words of an `errno`.
std::string Cause(int error) { return std::generic_category().message(error); }

// `Couldn't <verb> <name>: <cause>`.
std::string Couldnt(const std::string &verb,
                    const fileoperations::Failure &failure) {
  return "Couldn't " + verb + " " + failure.name + ": " + Cause(failure.error);
}

// The read, write and execute letters of the three bits of an owner, a group
// or the others.
std::string Letters(std::uint32_t bits) {
  constexpr std::uint32_t kRead = 04;
  constexpr std::uint32_t kWrite = 02;
  constexpr std::uint32_t kExecute = 01;
  std::string letters;
  letters += (bits & kRead) != 0 ? 'r' : '-';
  letters += (bits & kWrite) != 0 ? 'w' : '-';
  letters += (bits & kExecute) != 0 ? 'x' : '-';
  return letters;
}

// A failure that has a verb of its own and a cause or words of its own.
struct Wording {
  fileoperations::Reason reason;
  std::string_view verb;
  std::string_view words;
};

// The failures worded `Couldn't <verb> <name>: <cause>`.
constexpr std::array<Wording, 5> kCaused{{
    {.reason = fileoperations::Reason::kMakeFolder,
     .verb = "make the folder",
     .words = ""},
    {.reason = fileoperations::Reason::kRename, .verb = "rename", .words = ""},
    {.reason = fileoperations::Reason::kMoveToTrash,
     .verb = "move to the Trash",
     .words = ""},
    {.reason = fileoperations::Reason::kPutBack,
     .verb = "put back",
     .words = ""},
    {.reason = fileoperations::Reason::kDuplicate,
     .verb = "duplicate",
     .words = ""},
}};

// The failures worded `Couldn't <verb> <name>: <words>`.
constexpr std::array<Wording, 3> kPlain{{
    {.reason = fileoperations::Reason::kPutBackNoFolder,
     .verb = "put back",
     .words = "its folder is gone"},
    {.reason = fileoperations::Reason::kTooBig,
     .verb = "duplicate",
     .words = "it's over 64 MB or 1,000 items"},
    {.reason = fileoperations::Reason::kSpecialFile,
     .verb = "duplicate",
     .words = "it holds a special file"},
}};

// The failures that each have a wording of their own.
std::string OtherFailureLine(const fileoperations::Failure &failure) {
  const std::string &name = failure.name;
  switch (failure.reason) {
    case fileoperations::Reason::kPutBackTaken:
      return "Couldn't put back " + name + ": " + name + " is already there";
    case fileoperations::Reason::kEmptyTrash:
      return "Couldn't delete " + fileoperations::CountText(failure.count) +
             " in the Trash";
    case fileoperations::Reason::kUndoChanged:
      return "Couldn't undo: " + name + " has changed";
    default:
      return "";
  }
}

}  // namespace

std::string RuleLine(fileoperations::NameRule rule, const std::string &name) {
  switch (rule) {
    case fileoperations::NameRule::kEmpty:
      return "A name can't be empty";
    case fileoperations::NameRule::kSlash:
      return "A name can't contain /";
    case fileoperations::NameRule::kDot:
      return "A name can't be . or ..";
    case fileoperations::NameRule::kTooLong:
      return "A name can be at most 255 bytes";
    case fileoperations::NameRule::kTaken:
      return name + " is already taken";
  }
  return "";
}

std::string FailureLine(const fileoperations::Failure &failure) {
  for (const Wording &caused : kCaused) {
    if (caused.reason == failure.reason) {
      return Couldnt(std::string(caused.verb), failure);
    }
  }
  for (const Wording &plain : kPlain) {
    if (plain.reason == failure.reason) {
      return "Couldn't " + std::string(plain.verb) + " " + failure.name + ": " +
             std::string(plain.words);
    }
  }
  return OtherFailureLine(failure);
}

std::string GoToLine(const filechooser::GoToRefusal &refusal) {
  switch (refusal.reason) {
    case filechooser::GoToReason::kNotPath:
    case filechooser::GoToReason::kOutsideHome:
      return "Type a path that starts with / or ~";
    case filechooser::GoToReason::kNoFolder:
      return "There's no folder at " + refusal.path;
    case filechooser::GoToReason::kTrash:
      return "The Trash can't be shown here";
  }
  return "";
}

std::string PinTooLongLine(const PinTooLong &refusal) {
  return "Couldn't add " + refusal.name +
         " to the sidebar: its path is too long";
}

std::string StatusText(std::size_t count, std::uint64_t bytes,
                       const std::optional<StatusSelection> &selected) {
  std::string text =
      fileoperations::CountText(count) + ", " + fileoperations::SizeText(bytes);
  if (selected) {
    text += ' ';
    text += fileoperations::kDash;
    text += " " + selected->name + ", " + selected->size_text;
  }
  return text;
}

std::string PermissionsText(std::uint32_t mode) {
  constexpr std::uint32_t kPermissionBits = 0777;
  constexpr std::uint32_t kEachWho = 3;
  constexpr std::uint32_t kEachWhoBits = 07;
  const std::uint32_t bits = mode & kPermissionBits;
  std::string letters;
  for (std::uint32_t who = 0; who < kEachWho; ++who) {
    const std::uint32_t shift = (kEachWho - 1 - who) * kEachWho;
    letters += Letters((bits >> shift) & kEachWhoBits);
  }
  constexpr int kOctal = 8;
  std::string octal(1, static_cast<char>('0' + (bits % kOctal)));
  std::uint32_t rest = bits / kOctal;
  while (rest > 0) {
    octal.insert(octal.begin(), static_cast<char>('0' + (rest % kOctal)));
    rest /= kOctal;
  }
  return letters + " (" + octal + ")";
}

std::string PropertiesTitle(const std::string &path) {
  // `/` has no base name: it is the computer (files-whole-filesystem R4).
  if (path.size() == 1 && path.front() == '/') {
    return std::string(filechooser::kComputerName) + " Properties";
  }
  return fileoperations::DisplayName(fileoperations::BaseName(path)) +
         " Properties";
}

std::vector<PropertyRow> PropertiesRows(const std::string &path,
                                        const fileoperations::Entry &entry,
                                        const std::string &kind_text,
                                        const std::string &count_text) {
  std::string size(fileoperations::kDash);
  if (entry.kind == fileoperations::Kind::kDocument) {
    size = fileoperations::SizeText(entry.size) + " (" +
           std::to_string(entry.size) + " bytes)";
  } else if (entry.kind == fileoperations::Kind::kFolder) {
    size = count_text;
  }
  return {
      {.label = "Path", .value = fileoperations::Printable(path)},
      {.label = "Kind", .value = kind_text},
      {.label = "Size", .value = size},
      {.label = "Modified",
       .value = entry.modified ? fileoperations::LongDateText(*entry.modified)
                               : std::string(fileoperations::kDash)},
      {.label = "Permissions", .value = PermissionsText(entry.mode)},
  };
}

std::string EmptyTrashText(std::size_t count) {
  return "Delete the " + fileoperations::CountText(count) +
         " in the Trash for good? This can't be undone.";
}

}  // namespace solibre::files
