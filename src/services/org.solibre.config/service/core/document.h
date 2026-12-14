// The config file as a KDL document: checking it (R27), changing only the
// nodes clients write or the service adds (R23, R25, R26, R29), merging the
// keys written since it was last read (R31), and rendering it. Pure; no system
// call.
#ifndef SOLIBRE_CONFIG_SERVICE_CORE_DOCUMENT_H_
#define SOLIBRE_CONFIG_SERVICE_CORE_DOCUMENT_H_

#include <kdl.h>

#include <cstddef>
#include <expected>
#include <map>
#include <string>
#include <string_view>

#include "core/schema.h"
#include "core/types.h"

namespace solibre::config {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// Why a file can't be read or written, in the words the log uses: the
/// parser's message, `not UTF-8`, `too large`, `no config node` or `nested too
/// deeply`.
struct Problem {
  std::string message;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The most a config file holds, in bytes (the spec's Limits).
inline constexpr std::size_t kFileLimit = std::size_t{256} * 1024;

/// The keys clients wrote since the file was last read, with their values.
using WrittenKeys = std::map<KeyId, Value>;

/// R27: the text as a document, or what is wrong with it. It is valid KDL v2
/// and UTF-8, at most `kFileLimit` bytes, and its last top-level `config` node
/// has the property `schema` equal to `version`.
[[nodiscard]] std::expected<kdl::Document, Problem> CheckFile(
    std::string_view text, int version);

/// The last top-level `config` node of a document `CheckFile` accepted, or
/// made by `DefaultDocument`.
[[nodiscard]] kdl::Node &ConfigNode(kdl::Document &document);
[[nodiscard]] const kdl::Node &ConfigNode(const kdl::Document &document);

/// A document of one `config schema=<version>` node holding every key of the
/// schema at its default.
[[nodiscard]] kdl::Document DefaultDocument(const SchemaTree &tree);

/// R23, R25, R26, R29: writes each written key as its last node's replacement
/// in place, or appended after its siblings, making the groups on the way and
/// replacing a node on the way that isn't a group. Every other node stays as
/// it is. With `add_missing`, a key with no node at all, those of a missing
/// group included, is then appended with its default, in schema order; an
/// invalid node is left. Returns whether it added any key.
bool ApplyWrites(kdl::Document &document, const SchemaTree &tree,
                 const WrittenKeys &written, bool add_missing);

/// R31: a document read again takes the clients' written keys over what the
/// file now holds, and every other node stays as the file has it.
void Rebase(kdl::Document &document, const SchemaTree &tree,
            const WrittenKeys &written);

/// The file's text: the two header comment lines naming the app id and config
/// name, then the document. A document the writer can't write is a problem,
/// never a file of the header alone (R40).
[[nodiscard]] std::expected<std::string, Problem> Render(
    const kdl::Document &document, std::string_view app_id,
    std::string_view name);

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_SERVICE_CORE_DOCUMENT_H_
