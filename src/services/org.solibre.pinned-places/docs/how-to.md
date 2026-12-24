# How-to guides

Each guide does one task with a `Pins` client. They assume you have read the
[tutorial](tutorial.md).

## Watch the client on the toolkit's loop

The client has one descriptor for its whole life. Hand it to config's loop
watch helper, which watches it on the toolkit's `Application` and calls
`Dispatch()` once for each turn it is readable:

```cpp
#include "config_watch.h"   // the loop watch helper
#include "pinned_places.h"

using solibre::config::ConfigWatches;
using solibre::config::WatchedConfig;
using solibre::pinned_places::Pins;

Pins pins = Pins::Open("notes: ");
const std::array<WatchedConfig, 1> watched{
    {{.name = "pinned-places",
      .descriptor = pins.EventFd(),
      .dispatch = [&pins] { pins.Dispatch(); }}}};
ConfigWatches<Application> watches(application, "notes", watched, say);
```

A refused watch is said as `notes: cannot watch the pinned-places config` and the
app runs on; its list then changes only by its own requests. A client that could
not make its descriptor has -1, which the helper skips.

## Show the list in your windows and keep it current

Read `Pinned()` when you build a window, and add a listener that rebuilds what
shows the list:

```cpp
pins.OnChange([&](const std::vector<std::string> &list) {
  for (Window &window : windows) { window.ShowPins(list); }
});
```

The listener runs only inside `Dispatch()`. It is called for another client's
change, for the first list, for a list that arrives again after a reconnect and
for an answer that differs from what you applied. It isn't called for your own
`Pin`, `Unpin`, `Follow` or `Drop`: the call's result tells you the list changed,
and `Pinned()` already shows it, so update your windows yourself.

## Hand the list to the file chooser

An app that shows the file chooser's sidebar opens a `PinnedPlacesStore`, the
file-chooser library's `PinStore` over a `Pins` client, and hands it to
`FolderChooser` and its windows, which read the list, show it and send each
request through it. The store's listeners run inside `Dispatch()`, so the app
watches `EventFd()` as above:

```cpp
#include "file_chooser/pinned_places_store.h"

using solibre::pinned_places::PinnedPlacesStore;

PinnedPlacesStore pins = PinnedPlacesStore::Open("notes: ");
pins.AwaitSynced(std::chrono::steady_clock::now() + std::chrono::seconds(1));
RunNotes(pins);   // takes the file chooser's PinStore &
```

The window code never names `Pins`: `Pin`, `Unpin`, `Follow` and `Drop` come
back as `PinRefusal`, the chooser's own refusal.

## Wait at the start and at the exit

An app that changes pins waits for the service at its start, so the first window
shows the real list, and once more after its loop ends, so the service has its
last requests. Give both waits one deadline each:

```cpp
const auto start = std::chrono::steady_clock::now() + std::chrono::seconds(1);
pins.AwaitSynced(start);
const int status = Run();
pins.AwaitSynced(std::chrono::steady_clock::now() + std::chrono::seconds(1));
```

The wait blocks on the client's descriptor alone, and a signal does not end it
early. Begun synced, or past its deadline, it dispatches once and returns. An app
that only reads the list, such as Text Editor, Spreadsheet or the demo, runs no
wait: its windows read `Pinned()` when they open and follow the listener
afterward.

## Follow a rename and a move to the Trash

When a folder is renamed, every pin at or below it moves with it. Tell the
service once:

```cpp
auto moved = pins.Follow("/users/user/old", "/users/user/new");
```

The service replaces the leading `old` with `new` in each pin at or below it, in
place, and removes a pin that is then over 1,024 bytes. When a folder moves to the
Trash, drop it and the pins below it:

```cpp
auto gone = pins.Drop("/users/user/old");
```

Both give whether `Pinned()` changed. Send them only when a pin is at or below the
folder; the service has no reason to be asked otherwise.

## Check a refusal

`Pin`, `Unpin`, `Follow` and `Drop` return `std::expected<bool, Refusal>`:

```cpp
if (auto result = pins.Pin(path); !result) {
  if (result.error() == solibre::pinned_places::Refusal::kFull) { /* 16 are pinned */ }
}
```

`kInvalidPath` means the path is not a pin path: 1 to 1,024 bytes of valid
UTF-8, beginning with `/`, with no empty, `.` or `..` segment and no trailing `/`.
`kFull` means 16 are pinned and the path is not one of them. Nothing is sent for a
refused request.

## Test against a socket of your own

Set `Options::socket_path` to the path of a socket, such as a scripted service in a
test. A path with no socket is an unreachable service, which the client handles
by keeping the list in memory.

```cpp
Pins pins = Pins::Open("test: ", {.socket_path = socket});
```

## Look at the list from a shell

`pinned-places-probe` is built on the library. It prints the list, or pins or
unpins a folder:

```sh
pinned-places-probe list
pinned-places-probe pin /users/user/notes
pinned-places-probe unpin /users/user/notes
```

It exits 3 with `pinned-places-probe: no service` when the service doesn't answer
within 5 seconds, and prints `refused <refusal>` and exits 1 for a refused
request.
