// A libFuzzer harness over the devices interface's decoder of what the
// helper side sends (seat-helper-split Q2).
#include "fuzz_codec.h"
#include "protocol/devices.h"

SOLIBRE_FUZZ_DECODER(solibre::display::protocol::devices::DecodeFromHelper)
