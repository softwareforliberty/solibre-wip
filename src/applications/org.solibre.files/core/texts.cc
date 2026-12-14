#include "texts.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "browse/core/files_ports.h"
#include "browse/core/listing.h"
#include "entry_names.h"
#include "failure.h"
#include "path_text.h"

namespace solibre::files {

namespace {

// The em dash that separates the status bar's selected entry and stands for
// what can't be read.
constexpr const char *kDash = "\xe2\x80\x94";

// The words of an `errno`.
std::string Cause(int error) { return std::generic_category().message(error); }

// `Couldn't <verb> <name>: <cause>`.
std::string Couldnt(const std::string &verb, const Failure &failure) {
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
  Reason reason;
  std::string_view verb;
  std::string_view words;
};

// The failures worded `Couldn't <verb> <name>: <cause>`.
constexpr std::array<Wording, 5> kCaused{{
    {Reason::kMakeFolder, "make the folder", ""},
    {Reason::kRename, "rename", ""},
    {Reason::kMoveToTrash, "move to the Trash", ""},
    {Reason::kPutBack, "put back", ""},
    {Reason::kDuplicate, "duplicate", ""},
}};

// The failures worded `Couldn't <verb> <name>: <words>`.
constexpr std::array<Wording, 3> kPlain{{
    {Reason::kPutBackNoFolder, "put back", "its folder is gone"},
    {Reason::kTooBig, "duplicate", "it's over 64 MB or 1,000 items"},
    {Reason::kSpecialFile, "duplicate", "it holds a special file"},
}};

// The failures that each have a wording of their own.
std::string OtherFailureLine(const Failure &failure) {
  const std::string &name = failure.name;
  switch (failure.reason) {
    case Reason::kPutBackTaken:
      return "Couldn't put back " + name + ": " + name + " is already there";
    case Reason::kEmptyTrash:
      return "Couldn't delete " + ItemsText(failure.count) + " in the Trash";
    case Reason::kUndoChanged:
      return "Couldn't undo: " + name + " has changed";
    case Reason::kOutsideHome:
      return "Files shows only folders in your home folder";
    case Reason::kNoFolder:
      return "There's no folder at " + name;
    case Reason::kPinTooLong:
      return "Couldn't add " + name + " to the sidebar: its path is too long";
    default:
      return "";
  }
}

}  // namespace

std::string RuleLine(NameRule rule, const std::string &name) {
  switch (rule) {
    case NameRule::kEmpty:
      return "A name can't be empty";
    case NameRule::kSlash:
      return "A name can't contain /";
    case NameRule::kDot:
      return "A name can't be . or ..";
    case NameRule::kTooLong:
      return "A name can be at most 255 bytes";
    case NameRule::kTaken:
      return name + " is already taken";
  }
  return "";
}

std::string FailureLine(const Failure &failure) {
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

std::string ItemsText(std::size_t count) {
  return std::to_string(count) + (count == 1 ? " item" : " items");
}

std::string StatusText(std::size_t count, std::uint64_t bytes,
                       const std::optional<StatusSelection> &selected) {
  std::string text = ItemsText(count) + ", " + SizeText(bytes);
  if (selected) {
    text += std::string(" ") + kDash + " " + selected->name + ", " +
            selected->size_text;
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
  return DisplayName(BaseName(path)) + " Properties";
}

std::vector<PropertyRow> PropertiesRows(const std::string &path,
                                        const Entry &entry,
                                        const std::string &kind_text,
                                        const std::string &count_text) {
  std::string size = kDash;
  if (entry.kind == Kind::kDocument) {
    size = SizeText(entry.size) + " (" + std::to_string(entry.size) + " bytes)";
  } else if (entry.kind == Kind::kFolder) {
    size = count_text;
  }
  return {
      {"Path", Printable(path)},
      {"Kind", kind_text},
      {"Size", size},
      {"Modified",
       entry.modified ? LongDateText(*entry.modified) : std::string(kDash)},
      {"Permissions", PermissionsText(entry.mode)},
  };
}

std::string EmptyTrashText(std::size_t count) {
  return "Delete the " + ItemsText(count) +
         " in the Trash for good? This can't be undone.";
}

}  // namespace solibre::files
