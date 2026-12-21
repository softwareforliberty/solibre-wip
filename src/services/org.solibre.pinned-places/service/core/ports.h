// What the service's pure core takes from, and gives to, its edges: the log,
// the stored list, and the core's own forms of a user id, a connection and
// what a connection received. `service/sys` implements the ports. Pure; no
// system call.
#ifndef SOLIBRE_PINNED_PLACES_SERVICE_CORE_PORTS_H_
#define SOLIBRE_PINNED_PLACES_SERVICE_CORE_PORTS_H_

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "core/pin_list.h"

namespace solibre::pinned_places::service {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// A user id, as `SO_PEERCRED` gives it.
using Uid = std::uint32_t;

/// One accepted connection, as the edge names it.
using ConnId = std::uint32_t;

/// What a connection received: one packet, and what the kernel said of it.
struct Inbound {
  std::vector<std::byte> bytes;
  /// The packet was cut off.
  bool truncated = false;
  /// Descriptors or other control data came with it.
  bool had_control = false;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Where the service's lines go: the kernel log, through standard error.
class Log {
 public:
  virtual ~Log() = default;

  /// Writes `text` as one line.
  virtual void Line(std::string_view text) = 0;

 protected:
  Log() = default;
  Log(const Log &) = default;
  Log &operator=(const Log &) = default;
  Log(Log &&) = default;
  Log &operator=(Log &&) = default;
};

/// Where the list is kept: the config (R7).
class ListStore {
 public:
  virtual ~ListStore() = default;

  /// Keeps `list` as the stored one.
  virtual void Store(const List &list) = 0;

 protected:
  ListStore() = default;
  ListStore(const ListStore &) = default;
  ListStore &operator=(const ListStore &) = default;
  ListStore(ListStore &&) = default;
  ListStore &operator=(ListStore &&) = default;
};

}  // namespace solibre::pinned_places::service

#endif  // SOLIBRE_PINNED_PLACES_SERVICE_CORE_PORTS_H_
