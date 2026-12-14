// Every line the service logs (the spec's Messages), and the one place client
// text enters one. Pure; no system call.
#ifndef SOLIBRE_CONFIG_SERVICE_CORE_MESSAGES_H_
#define SOLIBRE_CONFIG_SERVICE_CORE_MESSAGES_H_

#include <string>
#include <string_view>

#include "layout.h"
#include "ports.h"

/// A line holds a client's app id, config name or key path only once it meets
/// its rule: an app id that doesn't is written `an invalid app id`, and a
/// config name `an invalid config name`. A line about an address has the
/// absolute path of its config file, from the `Layout`. An `error` is an errno.
namespace solibre::config::messages {

/// The text of an errno, as `strerror` gives it.
[[nodiscard]] std::string ErrorText(int error);

/// R27: `<path>: broken (<problem>); moved to <name>`.
[[nodiscard]] std::string Broken(const Layout &layout, const Address &address,
                                 std::string_view problem,
                                 std::string_view moved_to);
/// R28, R50: `<path>: not a <folder|file|socket>; moved to <name>`.
[[nodiscard]] std::string NotA(std::string_view path, std::string_view what,
                               std::string_view moved_to);
/// R24: a wrong owner or group.
[[nodiscard]] std::string WrongOwner(std::string_view path, Uid uid, Uid gid,
                                     std::string_view moved_to);
/// R24: a file or folder it can neither read nor replace.
[[nodiscard]] std::string CannotReadOrReplace(std::string_view path, int error,
                                              std::string_view moved_to);
/// R33: a source it can't migrate; `problem` is R27's, or `ErrorText`'s.
[[nodiscard]] std::string CannotMigrate(const Layout &layout,
                                        const Address &address, int from,
                                        std::string_view problem);
/// R26.
[[nodiscard]] std::string InvalidValue(const Layout &layout,
                                       const Address &address,
                                       std::string_view key_path);
/// R33.
[[nodiscard]] std::string Migrated(const Layout &layout, const Address &address,
                                   int from);
/// R35.
[[nodiscard]] std::string MigrationFailed(const Layout &layout,
                                          const Address &address, int from,
                                          std::string_view operation,
                                          std::string_view key_path);
/// R34.
[[nodiscard]] std::string NoMigration(const Layout &layout,
                                      const Address &address, int from);
/// R38.
[[nodiscard]] std::string SchemaConflict(const Address &address);
/// R40: the config file's path, whatever part of the path failed.
[[nodiscard]] std::string CannotWrite(const Layout &layout,
                                      const Address &address, int error,
                                      int retry_seconds);
/// R40's missing scope root on a reload, and R41.
[[nodiscard]] std::string CannotRead(const Layout &layout,
                                     const Address &address, int error,
                                     int retry_seconds);
/// R42, R48: a refusal, with the app id the client named.
[[nodiscard]] std::string Refused(Uid uid, std::string_view app_id,
                                  std::string_view refusal);
/// R45, R46, R47.
[[nodiscard]] std::string Ended(Uid uid, std::string_view problem);
/// R50.
[[nodiscard]] std::string CannotCreate(std::string_view path, int error);
/// R49: the service's arguments aren't one edition id.
[[nodiscard]] std::string Usage();
/// Any other fatal error: `<what failed>: <strerror>`.
[[nodiscard]] std::string Fatal(std::string_view what, int error);

}  // namespace solibre::config::messages

#endif  // SOLIBRE_CONFIG_SERVICE_CORE_MESSAGES_H_
