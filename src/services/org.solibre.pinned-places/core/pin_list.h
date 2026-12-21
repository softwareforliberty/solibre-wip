// The rules of the pinned folders: what a pin path is, and what each request
// does to the list. The service applies them to answer a request and the
// client library applies them to show one at once (R27, R28), so they are
// written once. Pure; no system call.
#ifndef SOLIBRE_PINNED_PLACES_CORE_PIN_LIST_H_
#define SOLIBRE_PINNED_PLACES_CORE_PIN_LIST_H_

#include <cstddef>
#include <expected>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "core/pin_types.h"

namespace solibre::pinned_places {

/// The pinned folders, in order: at most `kMostPins` pin paths, no two equal.
using List = std::vector<std::string>;

/// Whether `text` is a pin path: 1 to `kMostPinBytes` bytes of valid UTF-8
/// that begins with `/` and is one or more segments joined by single `/`,
/// none of them empty, `.` or `..`, not ending in `/`.
[[nodiscard]] bool IsPinPath(std::string_view text);

/// `pin`: appends `path`.
struct PinRequest {
  std::string path;
};

/// `unpin`: removes `path`.
struct UnpinRequest {
  std::string path;
};

/// `follow`: renames, in each pin at or below `from`, that leading path to
/// `to`.
struct FollowRequest {
  std::string from;
  std::string to;
};

/// `drop`: removes every pin at or below `path`.
struct DropRequest {
  std::string path;
};

/// One request of a client.
using Request =
    std::variant<PinRequest, UnpinRequest, FollowRequest, DropRequest>;

/// Applies `request` to `list`, as R1 to R4 say. Gives whether the list
/// changed, or why the request is refused, in which case the list is
/// untouched.
[[nodiscard]] std::expected<bool, Refusal> Apply(const Request &request,
                                                 List &list);

/// What `Clean` makes of stored values.
struct Cleaned {
  List list;
  /// How many values it dropped.
  std::size_t dropped = 0;
};

/// The list that `values` make once each element that is not a pin path and
/// each later duplicate is dropped, order kept, and the first `kMostPins` are
/// kept (R9).
[[nodiscard]] Cleaned Clean(const std::vector<std::string> &values);

}  // namespace solibre::pinned_places

#endif  // SOLIBRE_PINNED_PLACES_CORE_PIN_LIST_H_
