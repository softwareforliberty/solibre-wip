// What a generated codec takes and gives: the packet a decoder reads, the
// packet an encoder makes, and the errors of both. Plain types, so that
// every program's codecs share them without sharing a transport.
#ifndef SOLIBRE_SERVICE_KIT_KIT_CODEC_TYPES_H_
#define SOLIBRE_SERVICE_KIT_KIT_CODEC_TYPES_H_

#include <cstddef>
#include <string>
#include <vector>

#include "kit/unique_fd.h"

namespace solibre::kit::codec {

/// One packet as received: its bytes, the descriptors that came with it, and
/// what the kernel says was cut off or sent besides descriptors.
struct Incoming {
  std::vector<std::byte> bytes;
  std::vector<UniqueFd> fds;
  bool truncated = false;
  bool other_control = false;
};

/// One packet to send; the descriptors are borrowed until the send returns.
struct Outgoing {
  std::vector<std::byte> bytes;
  std::vector<int> fds;
};

/// Why a decoder rejected a packet.
struct DecodeError {
  std::string problem;
};

/// Why an encoder refused a message.
struct EncodeError {
  std::string problem;
};

}  // namespace solibre::kit::codec

#endif  // SOLIBRE_SERVICE_KIT_KIT_CODEC_TYPES_H_
