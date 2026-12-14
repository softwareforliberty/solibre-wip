#include "messages.h"

#include <cstring>
#include <initializer_list>
#include <string>
#include <string_view>

#include "core/names.h"
#include "layout.h"
#include "ports.h"

namespace solibre::config::messages {

namespace {

constexpr std::string_view kPrefix = "config-service: ";
constexpr std::string_view kInvalidAppId = "an invalid app id";
constexpr std::string_view kInvalidConfigName = "an invalid config name";

// The line of these parts, after the service's name.
std::string Line(std::initializer_list<std::string_view> parts) {
  std::string text(kPrefix);
  for (const std::string_view part : parts) {
    text += part;
  }
  return text;
}

std::string_view AppText(const std::string &app) {
  return IsAppId(app) ? std::string_view(app) : kInvalidAppId;
}

// The address with a client's text that breaks its rule replaced, so that the
// path built from it holds none.
Address Safe(const Address &address) {
  Address safe = address;
  safe.app = std::string(AppText(address.app));
  if (!IsConfigName(address.name)) {
    safe.name = std::string(kInvalidConfigName);
  }
  return safe;
}

std::string FilePathOf(const Layout &layout, const Address &address) {
  return layout.FilePath(Safe(address));
}

}  // namespace

std::string ErrorText(int error) {
  // The service has one thread, so strerror's buffer is not shared.
  // NOLINTNEXTLINE(concurrency-mt-unsafe)
  return std::strerror(error);
}

std::string Broken(const Layout &layout, const Address &address,
                   std::string_view problem, std::string_view moved_to) {
  return Line({FilePathOf(layout, address), ": broken (", problem,
               "); moved to ", moved_to});
}

std::string NotA(std::string_view path, std::string_view what,
                 std::string_view moved_to) {
  return Line({path, ": not a ", what, "; moved to ", moved_to});
}

std::string WrongOwner(std::string_view path, Uid uid, Uid gid,
                       std::string_view moved_to) {
  const std::string owner = std::to_string(uid) + ":" + std::to_string(gid);
  return Line({path, ": owned by ", owner, "; moved to ", moved_to});
}

std::string CannotReadOrReplace(std::string_view path, int error,
                                std::string_view moved_to) {
  return Line({path, ": cannot read or replace (", ErrorText(error),
               "); moved to ", moved_to});
}

std::string CannotMigrate(const Layout &layout, const Address &address,
                          int from, std::string_view problem) {
  return Line({FilePathOf(layout, address), ": cannot migrate from version ",
               std::to_string(from), " (", problem, "); using the defaults"});
}

std::string InvalidValue(const Layout &layout, const Address &address,
                         std::string_view key_path) {
  return Line({FilePathOf(layout, address), ": ", key_path,
               ": invalid value; serving the default"});
}

std::string Migrated(const Layout &layout, const Address &address, int from) {
  return Line({FilePathOf(layout, address), ": migrated from version ",
               std::to_string(from)});
}

std::string MigrationFailed(const Layout &layout, const Address &address,
                            int from, std::string_view operation,
                            std::string_view key_path) {
  return Line({FilePathOf(layout, address), ": migration from version ",
               std::to_string(from), ": ", operation, " failed at ", key_path});
}

std::string NoMigration(const Layout &layout, const Address &address,
                        int from) {
  return Line({FilePathOf(layout, address), ": no migration from version ",
               std::to_string(from), "; using the defaults"});
}

std::string SchemaConflict(const Address &address) {
  const Address safe = Safe(address);
  return Line({safe.app, " ", safe.name, " ", std::to_string(safe.version),
               ": schema conflict; the later client gets its own defaults"});
}

std::string CannotWrite(const Layout &layout, const Address &address, int error,
                        int retry_seconds) {
  return Line({"cannot write ", FilePathOf(layout, address), ": ",
               ErrorText(error), "; retrying in ",
               std::to_string(retry_seconds), " s"});
}

std::string CannotRead(const Layout &layout, const Address &address, int error,
                       int retry_seconds) {
  return Line({"cannot read ", FilePathOf(layout, address), ": ",
               ErrorText(error), "; retrying in ",
               std::to_string(retry_seconds), " s"});
}

std::string Refused(Uid uid, std::string_view app_id,
                    std::string_view refusal) {
  const std::string text =
      IsAppId(app_id) ? std::string(app_id) : std::string(kInvalidAppId);
  return Line({"uid ", std::to_string(uid), ": refused ", text, ": ", refusal});
}

std::string Ended(Uid uid, std::string_view problem) {
  return Line(
      {"uid ", std::to_string(uid), ": ended the connection: ", problem});
}

std::string CannotCreate(std::string_view path, int error) {
  return Line({"cannot create ", path, ": ", ErrorText(error)});
}

std::string Usage() { return Line({"usage: config-service <edition-id>"}); }

std::string Fatal(std::string_view what, int error) {
  return Line({what, ": ", ErrorText(error)});
}

}  // namespace solibre::config::messages
