#include "service/core/messages.h"

#include <cstddef>
#include <string>
#include <string_view>

#include "service/core/ports.h"

namespace solibre::pinned_places::service::messages {

namespace {

constexpr std::string_view kLead = "pinned-places-service: ";

// A line: the service's lead and the parts.
std::string Line(std::string_view first, std::string_view second = {},
                 std::string_view third = {}, std::string_view fourth = {}) {
  std::string line(kLead);
  line.append(first).append(second).append(third).append(fourth);
  return line;
}

}  // namespace

std::string Dropped(std::size_t count) {
  return Line("dropped ", std::to_string(count),
              " stored pins that break the rules");
}

std::string Refused(Uid uid) {
  return Line("uid ", std::to_string(uid), ": refused");
}

std::string Ended(Uid uid, std::string_view problem) {
  return Line("uid ", std::to_string(uid), ": ended the connection: ", problem);
}

std::string CannotCreate(std::string_view path, std::string_view strerror) {
  return Line("cannot create ", path, ": ", strerror);
}

std::string Usage() { return Line("usage: pinned-places-service"); }

std::string Fatal(std::string_view what, std::string_view strerror) {
  return Line(what, ": ", strerror);
}

}  // namespace solibre::pinned_places::service::messages
