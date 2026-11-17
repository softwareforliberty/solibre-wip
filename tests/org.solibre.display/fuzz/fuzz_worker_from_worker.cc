// A libFuzzer harness over the worker interface's decoder of what the
// worker side sends (scene-workers Q2).
#include "fuzz_codec.h"
#include "protocol/worker.h"

SOLIBRE_FUZZ_DECODER(solibre::display::protocol::worker::DecodeFromWorker)
