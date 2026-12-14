// The names of moved-aside entries (R19, R24, R27, R28). Pure; no system call.
#ifndef SOLIBRE_CONFIG_SERVICE_CORE_ASIDE_H_
#define SOLIBRE_CONFIG_SERVICE_CORE_ASIDE_H_

#include <cstddef>
#include <cstdint>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace solibre::config {

/// How many moved-aside copies of one entry are kept (the spec's Definitions).
inline constexpr std::size_t kKeptAside = 3;

/// `<name>.broken-<YYYYMMDDTHHMMSSZ>` for the UTC time `utc_seconds` since the
/// epoch, with `-n` added when a copy of the same second is in `taken`: `n`
/// is one past the highest number any has, the unnumbered one being 1.
[[nodiscard]] std::string AsideName(std::string_view name,
                                    std::int64_t utc_seconds,
                                    const std::set<std::string> &taken);

/// The moved-aside copies of `name` among `entries` that are older than the
/// newest `kKeptAside`, which are to be removed. Only an entry of exactly the
/// shape `AsideName` makes is a copy: `<name>.broken-YYYYMMDDTHHMMSSZ`, then
/// optionally `-n` for an `n` of 2 or more with no leading zero. Every other
/// entry is another's, an app id of its own included, and is never named.
[[nodiscard]] std::vector<std::string> Prune(
    std::string_view name, const std::vector<std::string> &entries);

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_SERVICE_CORE_ASIDE_H_
