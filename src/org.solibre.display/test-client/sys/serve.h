// The test client's loop over its connection (R49, R50): what the worker sends,
// answered by `Client`, until the connection or the client ends.
#ifndef SOLIBRE_DISPLAY_TEST_CLIENT_SYS_SERVE_H_
#define SOLIBRE_DISPLAY_TEST_CLIENT_SYS_SERVE_H_

#include "core/client.h"

namespace solibre::display {

/// Answers the worker's messages on `fd` until the client is done: the exit
/// status. 0 when the connection ends or the client ends it; 1, with a
/// `test-client: <problem>` line, for a packet that is no message of the app
/// interface, a first message that is not `hello` or names no common version,
/// and a message the encoder refuses.
[[nodiscard]] int Serve(int fd, Client &client);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_TEST_CLIENT_SYS_SERVE_H_
