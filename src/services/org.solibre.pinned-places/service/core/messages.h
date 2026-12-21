// Every line the service logs (the spec's Messages), and the one place a
// client's or an errno's text enters one. Pure; no system call.
#ifndef SOLIBRE_PINNED_PLACES_SERVICE_CORE_MESSAGES_H_
#define SOLIBRE_PINNED_PLACES_SERVICE_CORE_MESSAGES_H_

#include <cstddef>
#include <string>
#include <string_view>

#include "service/core/ports.h"

/// Each line begins `pinned-places-service: `. A `strerror` is the text of an
/// errno, which the edge gives.
namespace solibre::pinned_places::service::messages {

/// The lead of the config library's line when it can't open its config (R11),
/// which the library follows with its own message.
inline constexpr std::string_view kCannotKeepLead =
    "pinned-places-service: cannot keep the pinned folders: ";

/// R9: `dropped <n> stored pins that break the rules`.
[[nodiscard]] std::string Dropped(std::size_t count);

/// R13: `uid <uid>: refused`.
[[nodiscard]] std::string Refused(Uid uid);

/// R15, R16: `uid <uid>: ended the connection: <problem>`.
[[nodiscard]] std::string Ended(Uid uid, std::string_view problem);

/// R12: `cannot create <path>: <strerror>`.
[[nodiscard]] std::string CannotCreate(std::string_view path,
                                       std::string_view strerror);

/// R19: `usage: pinned-places-service`.
[[nodiscard]] std::string Usage();

/// Any other fatal error: `<what failed>: <strerror>`.
[[nodiscard]] std::string Fatal(std::string_view what,
                                std::string_view strerror);

}  // namespace solibre::pinned_places::service::messages

#endif  // SOLIBRE_PINNED_PLACES_SERVICE_CORE_MESSAGES_H_
