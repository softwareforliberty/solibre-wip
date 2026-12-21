# Tutorial: your first Pins client

You will open a client of the pinned-places service, show the list it holds, pin
a folder, and see another client's change reach yours. It takes about ten
minutes. Every step builds on the last.

You need a booted Solibre system with the pinned-places service running, and
the library's header, `pinned_places.h`. The probe,
`pinned-places-probe`, plays the other client in step 5.

## 1. Open a client

A client is one `Pins` object. Opening it never fails and never waits. The text
you give is the start of the one line it writes if the service can't be
reached.

```cpp
#include "pinned_places.h"   // namespace solibre::pinned_places

using solibre::pinned_places::Pins;

Pins pins = Pins::Open("notes: ");
```

## 2. Wait for the first list

Right after `Open` the list is empty: the client hasn't heard from the service
yet. Wait for it, with a deadline, as the start of an app does.

```cpp
#include <chrono>

pins.AwaitSynced(std::chrono::steady_clock::now() + std::chrono::seconds(1));
```

`AwaitSynced` returns when the client holds the list, or at the deadline,
whichever is first. With no service it returns at the deadline and the client
carries on with an empty list in memory.

## 3. Show the list

```cpp
for (const std::string &path : pins.Pinned()) {
  // one folder of the sidebar
}
```

`Pinned()` does no I/O. It is the list last received, with each request of
yours that the service hasn't answered yet already applied.

## 4. Pin a folder

```cpp
auto pinned = pins.Pin("/users/user/notes");   // std::expected<bool, Refusal>
```

The folder is in `Pinned()` at once, and the request goes to the service. The
result is `true` when the list changed, `false` when the folder was pinned
already, and a `Refusal` when the path isn't a pin path (`kInvalidPath`) or 16
folders are pinned (`kFull`). A refused request sends nothing.

## 5. See another client's change

Tell the client what to do when the list changes other than by its own request,
and give it a loop. In a real app the toolkit's loop does the watching, as
the [how-to](how-to.md) shows; here a plain loop will do.

```cpp
pins.OnChange([](const std::vector<std::string> &list) {
  // show `list`
});

for (;;) {
  pins.Dispatch();   // does the work that is due, without blocking
  // wait until pins.EventFd() is readable, for example with poll()
}
```

In another terminal, as a user that may use the service, pin a folder with the
probe:

```sh
/system/current/services/org.solibre.pinned-places/pinned-places-probe pin /users/user/other
```

Your listener is called inside `Dispatch` with the new list, which has your
folder and the probe's. Unpin it with `pinned-places-probe unpin
/users/user/other` and the listener is called again.

## Where next

- [How-to guides](how-to.md) wire a client to an app's event loop.
- [Reference](reference.md) lists every call and refusal.
- [Explanation](explanation.md) says why it works this way.
