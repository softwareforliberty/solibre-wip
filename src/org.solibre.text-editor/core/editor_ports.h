// What Text Editor's pure core knows of files: the identity of one, why
// reading one failed, and what a read gave (text-editor R22). The views carry
// the reading out; the core only decides what the result means. Pure.
#ifndef SOLIBRE_TEXT_EDITOR_CORE_EDITOR_PORTS_H_
#define SOLIBRE_TEXT_EDITOR_CORE_EDITOR_PORTS_H_

#include <cstdint>
#include <variant>

#include "document_text.h"

namespace solibre::texteditor {

/// A file's identity: its device and inode, which two paths to one file share.
struct FileId {
  std::uint64_t device = 0;
  std::uint64_t inode = 0;

  friend bool operator==(const FileId &, const FileId &) = default;
};

/// Why a file couldn't be read.
struct ReadFailure {
  enum class Kind : std::uint8_t {
    kNotAFile,  ///< Not a regular file: a symlink, a directory, a FIFO, ...
    kNoMemory,  ///< The bytes wouldn't fit in memory.
    kError,     ///< The system refused, with `error`.
  };

  Kind kind = Kind::kError;
  /// The system's error number, when `kind` is `kError`.
  int error = 0;
};

/// A file read as text: its identity and its line ending.
struct ReadText {
  FileId file;
  Ending ending = Ending::kLf;
};

/// What reading and decoding a path gave: text, or why not.
using OpenResult = std::variant<ReadText, ReadFailure, NotText>;

}  // namespace solibre::texteditor

#endif  // SOLIBRE_TEXT_EDITOR_CORE_EDITOR_PORTS_H_
