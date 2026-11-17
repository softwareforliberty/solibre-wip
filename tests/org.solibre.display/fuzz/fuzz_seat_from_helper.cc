// A libFuzzer harness over the seat interface's decoder of what the
// helper side sends (scene-workers Q2).
#include "fuzz_codec.h"
#include "protocol/seat.h"

SOLIBRE_FUZZ_DECODER(solibre::display::protocol::seat::DecodeFromHelper)
