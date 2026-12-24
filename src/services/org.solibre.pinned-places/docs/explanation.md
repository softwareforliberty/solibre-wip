# Explanation

Why the pinned folders have a service of their own, and what that means for an
app that uses them. For the calls themselves see the [reference](reference.md).

## Why a service owns the pins

The pinned folders are shared. Files shows them in every window's sidebar, and
Text Editor, Spreadsheet and the toolkit demo show them in their Save and Open
windows. Before this service they were kept in Files' own `sidebar` config, and
Text Editor read that config,
which worked only because the config service lets any app open any app id's
configs.

A component that reads another's config depends on its schema and its migrations,
and one that writes can store what the owner's rules forbid. A shared thing with
no owner is worse. So [ADR 0029](../../../../docs/adr/0029-a-component-keeps-only-its-own-configs-shared-state-gets-a-service.md)
says a component reads and edits only the configs of its own app id, and that
state several components share gets a service that owns it. The pinned-places
service is that owner: it alone opens the config `pinned`, under its own app id,
checks every change against the list's rules, and sends each change to every
client. The gate's `config-app-id` rule refuses, when the code is built, a config
open whose app id is another bundle's. Enforcing it while the system runs waits
for per-app identities in the sandbox.

## How a change reaches every client

Each client holds one connection to the service. The service handles one request at
a time, across every connection, in the order it reads them, and answers each on
its own connection with the list as it then is. After each change it sends
`changed` with the new list to every other welcomed connection, before it handles
another request. So two clients that pin different folders at the same moment both
land, in the order handled, and both end with the same list.

A client doesn't wait for the answer. `Pin`, `Unpin`, `Follow` and `Drop` apply to
`Pinned()` at once, so a window can show the change in the same turn, and send the
request. The answer then replaces the client's guess with the service's list. When
they differ, such as a `full` refusal after another client pinned the sixteenth
folder, the listener is told, because that is a change the app didn't make.

## No threads, one descriptor

The library starts no thread and installs no signal handler, as the config
library doesn't. Its one descriptor is readable while `Dispatch` has work, so an
app puts it in the event loop it has already, and `Dispatch` does what is due
without blocking. The one place the library blocks is `AwaitSynced`, which an app
calls at its start and its exit.

## With no service

A client never fails to open and never waits. While the service is unreachable
`Pinned()` and the requests still work, in memory: the pins an app makes show in
its windows, and the client writes one line, the first time, saying it keeps the
pinned folders in memory. It reconnects after 100 ms and then at longer waits, up
to 2 seconds. On each welcome it sends the requests that were unanswered, those
made while unreachable included, and the service's list with them applied becomes
`Pinned()`. A request made while there was no service reaches it later, and a
pin made in memory is lost only if the app ends first.

The service itself starts only when the config service has its values and doesn't
accept a connection until then, so a client sees it as unreachable meanwhile. Once
it runs, a loss of the config service doesn't stop it: it serves and changes the
list, and its config library sends the changes on reconnecting.

## Why requests, not "store this list"

Files used to write the whole list. Two clients that did so at once lost one
change, and the config's rules were the only check. A request says what the user
did: pin this, unpin that, this folder was renamed, this one went to the Trash.
The service can apply it to the list as it is now, which is what makes two
clients' changes land together, and it checks the path and the limit in one place.

`Follow` and `Drop` are requests too, so a rename in one Files window moves the
pin that another client has, in the same step.

## The order of the list

A new pin goes last and a request keeps the others' order. There is no way to
reorder the list yet.

## What the system doesn't do yet

Two later tasks are not part of this one:

- **Reordering pins.** The list is in the order folders were pinned. Moving a pin
  would be a request of its own, and the sidebar would need a way to ask for it.
- **Pins of folders that are gone.** The service checks paths as text only and
  never looks at the file system, so a pin whose folder was deleted or never was
  a folder stays until a request changes it, and the sidebar says the folder can't
  be opened when it is clicked. Removing such a pin, or marking it, is a later
  task.

The list also starts empty: the pins Files kept in its `sidebar` config before this
service are not carried over.
