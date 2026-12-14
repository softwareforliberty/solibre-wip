// What the documents' pure core knows of files: the identity of one, why
// reading one failed, and what a read gave (text-editor R22). The views carry
// the reading out; the core only decides what the result means. Pure.
#ifndef SOLIBRE_DOCUMENTS_CORE_DOCUMENT_PORTS_H_
#define SOLIBRE_DOCUMENTS_CORE_DOCUMENT_PORTS_H_

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <expected>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <variant>

namespace solibre::documents
{

/// A document, named for as long as it is open. A number is never given
/// again.
using DocId = std::uint32_t;

/// A file's identity: its device and inode, which two paths to one file share.
struct FileId {
	std::uint64_t device = 0;
	std::uint64_t inode = 0;

	friend bool operator==(const FileId &, const FileId &) = default;
};

/// Why a file couldn't be read.
struct ReadFailure {
	enum class Kind : std::uint8_t {
		kNotAFile, ///< Not a regular file: a symlink, a directory, a FIFO, ...
		kNoMemory, ///< The bytes wouldn't fit in memory.
		kError,	   ///< The system refused, with `error`.
	};

	Kind kind = Kind::kError;
	/// The system's error number, when `kind` is `kError`.
	int error = 0;
};

/// Frees a block that `malloc` or `realloc` gave.
struct FreeBytes {
	// The block is `malloc`'d and grown by `realloc` (R22).
	// NOLINTNEXTLINE(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
	void operator()(char *block) const
	{
		std::free(block);
	}
};

/// What reading a file gave: its bytes in one block, which the document's
/// kind may change in place, and its identity.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct FileBytes {
	std::unique_ptr<char, FreeBytes> data;
	std::size_t size = 0;
	FileId file;

	/// The bytes, which the kind may change.
	[[nodiscard]] std::span<char> Bytes() const
	{
		return { data.get(), size };
	}
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Takes the next chunk of a document's bytes.
using ChunkSink = std::function<void(std::string_view)>;
/// Gives each chunk of a document's bytes to the sink, in order.
using ByteChunks = std::function<void(const ChunkSink &)>;

/// What reads, writes and looks for the files of documents. The edge
/// implements it; the core and its tests never touch the system.
class DocumentFiles {
    public:
	DocumentFiles() = default;
	DocumentFiles(const DocumentFiles &) = delete;
	DocumentFiles &operator=(const DocumentFiles &) = delete;
	DocumentFiles(DocumentFiles &&) = delete;
	DocumentFiles &operator=(DocumentFiles &&) = delete;
	virtual ~DocumentFiles() = default;

	/// Reads the file at `path`, following no symlink in its last segment and
	/// never waiting on a FIFO (R22): `kNotAFile` for anything that isn't a
	/// regular file, `kNoMemory` for bytes that won't fit, else the system's
	/// error.
	[[nodiscard]] virtual std::expected<FileBytes, ReadFailure>
	Read(const std::string &path) = 0;
	/// Writes the chunks to the file at `path` whole, so a failure leaves any
	/// file there as it was (R24, R25): `replace` keeps the mode of the file
	/// it replaces, else the file is new, of mode 0600, and a file already
	/// there is an error. Gives the new file's identity, or the system's
	/// error.
	[[nodiscard]] virtual std::expected<FileId, int>
	Save(const std::string &path, const ByteChunks &chunks,
	     bool replace) = 0;
	/// Whether anything, a symlink included, is named `name` in `folder`.
	[[nodiscard]] virtual bool Exists(const std::string &folder,
					  const std::string &name) = 0;
};

/// What the kind made of the bytes it read: a file it kept, or why not.
struct Opened {
	FileId file;
};

/// The kind can't use the file's bytes; `reason` is the kind's own number for
/// why, which its `UnreadableText` words.
struct Unreadable {
	int reason = 0;
};

/// What reading and decoding a path gave: a document, or why not.
using OpenResult = std::variant<Opened, ReadFailure, Unreadable>;

} // namespace solibre::documents

#endif // SOLIBRE_DOCUMENTS_CORE_DOCUMENT_PORTS_H_
