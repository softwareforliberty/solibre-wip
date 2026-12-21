# Explanation

Why the config library is the way it is. For the exact rules, see
[the spec](../../../../docs/specs/config-service/spec.md) and
[the design](../../../../docs/specs/config-service/design.md).

## Concepts

- A **config** is the values at one address: a *scope*, your *app id*, a
  *schema version* and a *config name*. An app may have any number of config
  names per version.
- The **app id** is your bundle id, such as `org.solibre.paint`. The **config
  name** matches `[a-z0-9]+(-[a-z0-9]+)*`, such as `settings`.
- The **schema version** is a whole number from 1 to 65535. Raise it only when the
  shape of your data changes. It is not your app's version.
- A **key** holds one value. A **group** holds keys and groups. A key's name
  matches `[a-z][a-z0-9]*(-[a-z0-9]+)*`; its **key path** is the names from the
  top joined by `/`, such as `initial-states/color`.
- The **service** (`config-service`) keeps each config in a file, creates, repairs,
  validates, migrates and watches it, and tells every other client when it
  changes. The **default** of a key is its value in `T{}`.

## Why the service owns the files

Your app never opens a file. The service does, so that one process writes each
file atomically, repairs it, migrates it and watches it for hand edits, and so
that every client of one config sees the same values. A library that read and
wrote files itself would leave each app to repair its own, and two apps could
overwrite each other.

That is also why you never see a path or a format. The format is the service's, and
may change without your code changing.

## Why there are no config errors

A setting that is missing, invalid or unreadable is a fact the service settles, not
one your app should handle. The service fills in a missing key with its default,
serves an invalid value as its default, and moves a broken file aside and
rebuilds it. Your app reads `Get()`, which always holds a value that fits its
schema. So your code has no path for a bad config, and the paths it doesn't have
cannot be wrong.

## Why there are no threads

The library starts no thread and installs no signal handler. It gives you one
descriptor, and does its work when you call `Dispatch()`. That keeps the app in
charge of when a listener runs and which thread it runs on, and the library has
nothing to lock. The cost is that you put the descriptor in your own event loop.

## The guarantees

- `Open` returns a Config. It fails for nothing but a name that breaks its rule
  (`invalid-name`) and a schema, permission or limit the service refuses
  (`invalid-schema`, `not-permitted`, `limit`). It doesn't fail for an unreachable
  service or a file in any state. It fails with `limit` when the process can't
  make the Config's descriptors, and the service refuses `limit` when too many
  configs are failing to write or read their files, which is the one way a disk
  fault reaches an app: an `app` is refused a new open at 64 failing configs in
  all, or 48 counted for `app`.
- When the service's socket answers, `Open` returns once your values have arrived,
  or after 1 second, whichever is first. When the socket is missing, it returns at
  once and your values arrive later as a change event. `AwaitSynced` is the wait
  an app makes on purpose, to a deadline it picks.
- `Get()` cannot fail and does no I/O. Every bound key is valid.
- While the service is down, `Open` and `Edit` still succeed. `Get()` serves the
  values you last received, or the defaults, with your edits applied. The library
  reconnects after 100 ms, then 200, doubling up to 2 seconds, and sends the edits
  the service hasn't acknowledged, merged.
- When the service refuses a `hello` or an `open` you aren't waiting for, or a
  `write`, the library prints `config: <app-id> <config-name>: refused: <refusal>`
  to stderr once, stops talking to the service, and goes on serving and editing
  your values locally.
- Destroying a Config sends its merged autosaved edits without waiting and closes
  its connection. Unsaved edits are discarded, and edits the service never
  received are lost.

## Why a rewrite loses comments

The service rewrites a file by writing the values it holds, not by patching text.
It keeps every node and value, the unknown and invalid ones included, but not
comments or layout (R23 of the spec). Each file says so in its header comment.

## What the system doesn't do yet

- Every app runs as `app`, so any app can open any other app's configs, except
  those of a system component, whose app ids are refused. Real per-app
  enforcement waits for apps to get identities of their own. Meanwhile an app
  opens only its own app id, and the gate refuses a config open that names
  another bundle's app id (see [ADR 0029](../../../../docs/adr/0029-a-component-keeps-only-its-own-configs-shared-state-gets-a-service.md));
  state that several components share gets a service that owns it, such as the
  [pinned-places service](../../org.solibre.pinned-places/docs/README.md).
- **Secrets never go in a config.** The files are readable by every app. A
  separate store will hold secrets.

## Why the loop watch helper is in the library

Every app that edits a Config must dispatch it when its descriptor is readable,
and say so when it cannot. Written once in `config_watch.h`, over any loop that
can watch a descriptor, the helper keeps that wiring out of each app, and out of
the config edges, which may not name the toolkit. It names neither `config.h` nor
the toolkit, so the library stays below the toolkit (ADR 0026). The toolkit's
`Application` offers the borrowed form of `Watch` the helper needs, because the
Config, not the loop, owns its descriptor (ADR 0028).
