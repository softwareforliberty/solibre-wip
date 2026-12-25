// What a document app's files are: the bytes a read gives, the port that reads
// and writes them, the system's port and the check that bytes are text
// (spreadsheet R26, R52; text-editor R22, R24, R25).
#ifndef SOLIBRE_APP_FRAMEWORK_DOCUMENT_FILES_H_
#define SOLIBRE_APP_FRAMEWORK_DOCUMENT_FILES_H_

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <expected>
#include <functional>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <string_view>

#include <solibre/app-framework/export.h>

namespace solibre::appframework {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// A file's identity: its device and inode, which two paths to one file share.
struct FileId {
  /// The device the file is on.
  std::uint64_t device = 0;
  /// The file's inode.
  std::uint64_t inode = 0;

  /// Whether both are equal.
  friend bool operator==(const FileId &, const FileId &) = default;
};

/// Why a file couldn't be read (text-editor R22).
struct ReadFailure {
  /// The kinds of failure.
  enum class Kind : std::uint8_t {
    /// Not a regular file: a symlink, a directory, a FIFO, ...
    kNotAFile,
    /// The bytes wouldn't fit in memory.
    kNoMemory,
    /// The system refused, with `error`.
    kError,
  };

  /// What failed.
  Kind kind = Kind::kError;
  /// The system's error number, when `kind` is `kError`.
  int error = 0;
};

/// Why an app's document did not take a file's bytes.
enum class Refusal : std::uint8_t {
  /// The app can't read the bytes.
  kUnreadable,
  /// The document doesn't fit the app.
  kTooBig,
  /// The app can't hold the document for want of memory.
  kNoMemory,
};

/// Frees a block that `malloc` or `realloc` gave.
struct FreeBytes {
  /// Frees `block`, which is `malloc`'d and grown by `realloc`
  /// (text-editor R22).
  // NOLINTNEXTLINE(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
  void operator()(char *block) const { std::free(block); }
};

/// What reading a file gave: its bytes in one block, which a `Document` may
/// change in place, and the file's identity.
struct FileBytes {
  /// The block.
  std::unique_ptr<char, FreeBytes> data;
  /// How many bytes of it are the file's.
  std::size_t size = 0;
  /// The file's identity.
  FileId file;

  /// The bytes, which a `Document` may change.
  [[nodiscard]] std::span<char> Bytes() const { return {data.get(), size}; }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Takes the next chunk of a document's bytes.
using ChunkSink = std::function<void(std::string_view)>;
/// Gives each chunk of a document's bytes to the sink, in order.
using Chunks = std::function<void(const ChunkSink &)>;

/// What reads, writes and looks for the files of documents. An app gives the
/// `DocumentController` one: `SystemDocumentFiles` for the system's, or a
/// fake in a test.
class DocumentFiles {
 public:
  DocumentFiles() = default;
  DocumentFiles(const DocumentFiles &) = delete;
  DocumentFiles &operator=(const DocumentFiles &) = delete;
  DocumentFiles(DocumentFiles &&) = delete;
  DocumentFiles &operator=(DocumentFiles &&) = delete;
  virtual ~DocumentFiles() = default;

  /// Reads the file at `path`, following no symlink in its last segment and
  /// never waiting on a FIFO: `kNotAFile` for anything that isn't a regular
  /// file, `kNoMemory` for bytes that won't fit, else the system's error.
  [[nodiscard]] virtual std::expected<FileBytes, ReadFailure> Read(
      const std::string &path) = 0;
  /// Writes the chunks to the file at `path` whole, so a failure leaves any
  /// file there as it was: `replace` keeps the permission bits of the file it
  /// replaces, else the file is new, of mode 0600, and a file already there
  /// is an error. Gives the new file's identity, or the system's error.
  [[nodiscard]] virtual std::expected<FileId, int> Save(const std::string &path,
                                                        const Chunks &chunks,
                                                        bool replace) = 0;
  /// Whether anything, a symlink included, is named `name` in `folder`.
  [[nodiscard]] virtual bool Exists(const std::string &folder,
                                    const std::string &name) = 0;
};

/// The system's files.
class SOLIBRE_APP_FRAMEWORK_EXPORT SystemDocumentFiles final
    : public DocumentFiles {
 public:
  /// Files that read at most `most_bytes` of a file: a larger one is the
  /// `ReadFailure` `kNoMemory`, whatever memory is free.
  explicit SystemDocumentFiles(
      std::size_t most_bytes = std::numeric_limits<std::ptrdiff_t>::max());
  SystemDocumentFiles(const SystemDocumentFiles &) = delete;
  SystemDocumentFiles &operator=(const SystemDocumentFiles &) = delete;
  SystemDocumentFiles(SystemDocumentFiles &&) = delete;
  SystemDocumentFiles &operator=(SystemDocumentFiles &&) = delete;
  ~SystemDocumentFiles() override;

  /// See `DocumentFiles`.
  [[nodiscard]] std::expected<FileBytes, ReadFailure> Read(
      const std::string &path) override;
  /// See `DocumentFiles`.
  [[nodiscard]] std::expected<FileId, int> Save(const std::string &path,
                                                const Chunks &chunks,
                                                bool replace) override;
  /// See `DocumentFiles`.
  [[nodiscard]] bool Exists(const std::string &folder,
                            const std::string &name) override;

 private:
  std::unique_ptr<DocumentFiles> files_;
};

/// Whether `bytes` are text: valid UTF-8 holding no NUL.
[[nodiscard]] SOLIBRE_APP_FRAMEWORK_EXPORT bool IsText(
    std::span<const char> bytes);

}  // namespace solibre::appframework

#endif  // SOLIBRE_APP_FRAMEWORK_DOCUMENT_FILES_H_
