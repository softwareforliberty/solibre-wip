// A libFuzzer harness over the processes interface's decoder of what the
// helper side sends (seat-helper-split Q2).
#include "fuzz_codec.h"
#include "protocol/processes.h"

SOLIBRE_FUZZ_DECODER(solibre::display::protocol::processes::DecodeFromHelper)
