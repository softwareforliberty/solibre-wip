// A libFuzzer harness over the app interface's decoder of what the
// worker side sends (scene-workers Q2).
#include "fuzz_codec.h"
#include "protocol/app.h"

SOLIBRE_FUZZ_DECODER(solibre::display::protocol::app::DecodeFromWorker)
