#include "sys/process_ops.h"

#include <cerrno>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>

#include "core/processes.h"

namespace solibre::display {

bool ProcessTable::IsConnectedSeqpacket(int /*fd*/) { return false; }

std::expected<std::int32_t, int> ProcessTable::Start(
    Program /*program*/, std::span<const int> /*fds*/,
    std::string_view /*argument*/) {
  return std::unexpected(ENOSYS);
}

std::expected<void, int> ProcessTable::Signal(std::int32_t /*pid*/,
                                              int /*signal*/) {
  return std::unexpected(ESRCH);
}

bool ProcessTable::EndDisplayProcesses() { return false; }

}  // namespace solibre::display
