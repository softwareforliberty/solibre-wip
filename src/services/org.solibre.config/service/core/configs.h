// The registry of open configs: which clients have which config open, and the
// limits on that (R21, R37, R38, R39, R48). Each config decides its own loads
// and writes (`Entry`). It reaches the disk only through `Files`. It knows no
// wire type: keys are `PathValue`s and problems its own. Pure; no system call.
#ifndef SOLIBRE_CONFIG_SERVICE_CORE_CONFIGS_H_
#define SOLIBRE_CONFIG_SERVICE_CORE_CONFIGS_H_

#include <compare>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "core/schema.h"
#include "core/types.h"
#include "core/values.h"
#include "entry.h"
#include "layout.h"
#include "load.h"
#include "ports.h"

namespace solibre::config {

/// Why an open is refused `limit` (R48).
enum class OpenProblem : std::uint8_t {
  /// 64 clients have configs of the app id open.
  kTooManyForApp,
  /// 64 config names are stored for the app id, scope and version.
  kTooManyNames,
  /// 64 configs are failing, or 48 for `app` when `app` opens (R40).
  kTooManyKept
};

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// What an open gave: the client's values, one for each key of its schema by
/// `KeyId`, and the change events it caused for clients already holding the
/// config.
struct OpenedConfig {
  Values values;
  std::vector<Notice> notices;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

class Configs {
 public:
  /// The most clients with configs of one app id open, and the most config
  /// names stored for one app id, scope and version (the spec's Limits).
  static constexpr std::size_t kClientsPerApp = 64;
  static constexpr std::size_t kNamesPerApp = 64;
  /// The most failing configs, open or kept, and the most counted for `app`
  /// (R40).
  static constexpr std::size_t kMaxFailing = 64;
  static constexpr std::size_t kMaxFailingForApp = 48;
  /// Most items one `Files::Flush` call holds, so the descriptors it keeps
  /// open stay far under the process limit however many configs are unwritten.
  static constexpr std::size_t kFlushChunk = 64;

  Configs(Files &files, Watches &watches, Log &log, const Layout &layout)
      : loader_(files, layout, log),
        ports_{.files = files,
               .watches = watches,
               .log = log,
               .layout = layout,
               .loader = loader_} {}

  /// R24 to R29, R32 to R38: opens a config for a client. The client's values
  /// are the config's when its schema has the same shape, else its own
  /// defaults, and it is in conflict.
  /// `cap_class` is the caller's class, which `Configs` keeps with the client
  /// for `Write`: R40 refuses an open of a config not held while too many are
  /// failing, never for `exempt`.
  [[nodiscard]] std::expected<OpenedConfig, OpenProblem> Open(
      ClientRef client, CapClass cap_class, const Address &address,
      const SchemaTree &tree, double now);

  /// R37 to R39, R48: applies a client's write to the config it has open.
  [[nodiscard]] std::expected<WriteResult, WriteProblem> Write(
      ClientRef client, const std::vector<PathValue> &keys, double now);

  /// Closes a client's config: its unwritten changes are written at once, and
  /// the config is dropped once no client has it and nothing is unwritten.
  [[nodiscard]] std::vector<Notice> Close(ClientRef client, double now);
  /// Closes every config of a connection.
  [[nodiscard]] std::vector<Notice> CloseAll(std::uint32_t conn, double now);

  /// Whether the client has a config open.
  [[nodiscard]] bool Holds(ClientRef client) const {
    return clients_.contains(client);
  }
  /// How many configs the connection has open.
  [[nodiscard]] std::size_t OpenOn(std::uint32_t conn) const;

  /// R30: a watched path of `address` changed, so the file is read again once
  /// it settles. The change events come from `Tick`.
  void FileEvent(const Address &address, double now);

  /// Does what is due: writes, reloads and retries.
  [[nodiscard]] std::vector<Notice> Tick(double now);

  /// R52: writes every unwritten change in one batch, so each folder is
  /// synced once, and tries the writes that failed once more.
  void FlushAll(double now);

  /// When `Tick` has something to do, if ever (R53).
  [[nodiscard]] std::optional<double> NextDue() const;

  /// How many configs are held, for the tests.
  [[nodiscard]] std::size_t EntryCount() const { return entries_.size(); }

 private:
  /// An address with the app id first, so an app id's configs are a range.
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  struct EntryKey {
    std::string app;
    Scope scope = Scope::kEdition;
    int version = 0;
    std::string name;

    auto operator<=>(const EntryKey &) const = default;
  };
  // NOLINTEND(misc-non-private-member-variables-in-classes)

  struct ClientInfo {
    EntryKey key;
    CapClass cap_class = CapClass::kOther;
  };

  static EntryKey KeyOf(const Address &address) {
    return EntryKey{.app = address.app,
                    .scope = address.scope,
                    .version = address.version,
                    .name = address.name};
  }

  [[nodiscard]] std::size_t ClientsOfApp(const std::string &app) const;
  /// R40: whether an open of a config not held is refused for the failing
  /// configs, counted afresh.
  [[nodiscard]] bool TooManyFailing(CapClass cap_class) const;
  /// A first open of a config: refused for a cap R40 sets, else its entry,
  /// loaded.
  [[nodiscard]] std::expected<std::map<EntryKey, Entry>::iterator, OpenProblem>
  Admit(CapClass cap_class, const Address &address, const SchemaTree &tree,
        double now, std::vector<Notice> &notices);
  /// An open of a config already held: R38's fresh schema, and its load.
  void Reload(Entry &entry, const SchemaTree &tree, double now,
              std::vector<Notice> &notices);
  /// Drops an entry that no client has and nothing is unwritten for.
  void DropIfDone(std::map<EntryKey, Entry>::iterator found);

  /// One batch of `FlushAll`: the entries with something to write, through
  /// `Files::Flush` in chunks of `kFlushChunk`.
  void FlushBatch(double now);

  Loader loader_;
  Ports ports_;
  std::map<EntryKey, Entry> entries_;
  std::map<ClientRef, ClientInfo> clients_;
};

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_SERVICE_CORE_CONFIGS_H_
