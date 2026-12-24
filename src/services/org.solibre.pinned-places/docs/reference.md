# Reference

Every call, request, refusal, limit and message of the pinned-places service and
its client library. The API pages built by `make docs` have the full signatures.

```cpp
#include "pinned_places.h"   // namespace solibre::pinned_places
```

## Options

| Member | Is |
| --- | --- |
| `socket_path` | the socket to connect to; empty for the service's own, `/virtual/runtime/machine/org.solibre.pinned-places/socket`. A test replaces it |

## Pins

| Call | Does |
| --- | --- |
| `Pins::Open(lead, options = {})` | opens a client without waiting; never fails. `lead` begins the one line it writes the first time the service is unreachable |
| `Pinned()` | the list last received on the current connection, or the last one held, empty if none, with each unanswered request of this client applied in order. No I/O |
| `Pin(path)`, `Unpin(path)`, `Follow(from, to)`, `Drop(path)` | apply to `Pinned()` at once and send the request. Each gives `std::expected<bool, Refusal>`: whether `Pinned()` changed, or the refusal, in which case nothing is sent |
| `OnChange(listener)` | adds a listener, called in the order added, inside `Dispatch` only, with the new list each time `Pinned()` changes other than by this client's own request |
| `EventFd()` | the descriptor, readable while `Dispatch` has work, for the client's whole life; -1 when it could not be made |
| `Dispatch()` | does all the work that is due, without blocking |
| `Synced()` | whether the client holds a list received on its current connection and every request it sent is answered |
| `AwaitSynced(deadline)` | dispatches until `Synced()` or the deadline, blocking on the descriptor alone between dispatches; a signal doesn't end it early |

A `Pins` is move-only. Destroying it closes the connection without waiting;
requests the service hasn't read are lost. It starts no thread and installs no
signal handler.

## PinnedPlacesStore

The client library's second public header, for the apps that show a sidebar
through the file-chooser library: Files, Text Editor, Spreadsheet and the
toolkit demo.

```cpp
#include "file_chooser/pinned_places_store.h"   // namespace solibre::pinned_places
```

A `PinnedPlacesStore` is the file-chooser library's `PinStore` (its pins port)
over a `Pins` client. It can't be copied or moved and is used from the thread of the event
loop alone.

| Call | Does |
| --- | --- |
| `PinnedPlacesStore::Open(lead)` | opens a client without waiting; never fails. `lead` begins the one line the client writes the first time the service is unreachable |
| `PinnedPlacesStore::OpenAt(socket_path, lead)` | as `Open`, to the service at `socket_path`: the seam a test uses for a scripted service |
| `Pinned()` | the list last received or asked for, in order: a plain read |
| `Pin(path)`, `Unpin(path)`, `Follow(from, to)`, `Drop(path)` | as `Pins`', each giving `std::expected<bool, PinRefusal>`: `kFull` is `Refusal::kFull` and `kInvalidPath` is `Refusal::kInvalidPath` |
| `OnChanged(listener)` | adds a listener, called in the order added, inside `Dispatch` only, with no argument, each time the list changes other than by this store's own request, as `Pins::OnChange` |
| `Dispatch()`, `Synced()`, `EventFd()`, `AwaitSynced(deadline)` | as `Pins`' |

## Requests

| Request | Takes | Does | Refused |
| --- | --- | --- | --- |
| `pin` | a path | appends it; a path pinned already is no change | `invalid-path`; `full` when 16 are pinned and the path isn't one |
| `unpin` | a path | removes it, keeping the others' order; a path not pinned is no change | `invalid-path` |
| `follow` | an old and a new path | in each pin at or below the old path, replaces that leading path with the new one, in place; then removes a pin over 1,024 bytes, and keeps the first of pins now equal | `invalid-path` for either path |
| `drop` | a path | removes every pin at or below it | `invalid-path` |

A pin is *at or below* a path when it equals the path or begins with the path
followed by `/`. A **pin path** is a string of 1 to 1,024 bytes of valid UTF-8 that
begins with `/`, is one or more segments joined by single `/`, none of them empty,
`.` or `..`, and doesn't end in `/`. The service checks paths as text only: a pin
whose folder is gone stays until a request changes it.

## Refusals

| `Refusal` | Meaning |
| --- | --- |
| `kInvalidPath` | a path is not a pin path |
| `kFull` | the list holds 16 and the path is not one of them |

The wire also has `unsupported-version`, which ends a connection and which a client
handles itself.

## The list

At most 16 pin paths, no two equal, in order. A new pin is last. The service keeps
it in the config `pinned` of the app id `org.solibre.pinned-places` and no
other component opens that config.

## Limits

| Limit | Value | Past it |
| --- | --- | --- |
| Pins | 16 | `kFull` |
| A pin path | 1,024 bytes | `kInvalidPath` |
| Connections at once | 64 | the new one is closed at once |
| A message | 32 KiB | the connection is ended |
| Held for one connection | 64 answers or 64 KiB | the connection is ended |
| First message | 5 seconds after the accept | the connection is ended |

## Timing of a client

| Event | Time |
| --- | --- |
| First reconnect after the service is unreachable | 100 ms |
| Later reconnects | the wait doubles, up to 2 seconds |

## Messages

A client writes one line, in one write to standard error, the first time in its life
it finds the service unreachable, and never again:

```text
<lead>cannot reach the pinned-places service; keeping the pinned folders in memory
```

Config's loop watch helper writes `<app>: cannot watch the pinned-places config`
for a refused watch.

The service's lines, to the kernel log, begin `pinned-places-service: `:

| Text | When |
| --- | --- |
| `cannot keep the pinned folders: <message>` | its config can't be reached at its start, the fallback open's lead |
| `dropped <n> stored pins that break the rules` | stored values break the list's rules |
| `uid <uid>: refused` | a connection's uid is neither 0 nor `app`'s |
| `uid <uid>: ended the connection: <problem>` | a message that doesn't decode, out of turn or held too long |
| `cannot create <path>: <strerror>` | its socket can't be made; exits 1 |
| `usage: pinned-places-service` | any argument; exits 1 |
| `<what failed>: <strerror>` | any other fatal error; exits 1 |

## The service

| | |
| --- | --- |
| Bundle | `org.solibre.pinned-places`, run by init as `pinned-places` (uid and gid 106), with no capability |
| Socket | `/virtual/runtime/machine/org.solibre.pinned-places/socket`, `SOCK_SEQPACKET`, mode 0666; served to uid 0 and `app` |
| Stored config | edition scope, app id `org.solibre.pinned-places`, name `pinned`, key `pinned`, a list of at most 16 strings of at most 1,024 bytes |
| Signals | `SIGTERM` waits for its config to hold the list for up to a second, removes the socket and exits 0; `SIGHUP` is ignored |

## The probe

`/system/current/services/org.solibre.pinned-places/pinned-places-probe`, lead
`pinned-places-probe: `.

| Command | Does |
| --- | --- |
| `list` | prints each pin on a line, in order, and exits 0 |
| `pin <path>`, `unpin <path>` | sends the request; a refusal prints `refused <refusal>` and exits 1, otherwise exits 0 |

Each exits 3, printing `pinned-places-probe: no service`, when its wait ends with
the client not synced, and 2, printing `usage: pinned-places-probe
list|pin|unpin [<path>]`, for any other arguments.
