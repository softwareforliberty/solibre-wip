# How-to guides

Each recipe does one task, and assumes you know the basics from the
[tutorial](tutorial.md). For every call and limit, see the
[reference](reference.md).

- [Declare groups, an enum and a colour](#declare-groups-an-enum-and-a-colour)
- [Migrate a config from version 1 to version 2](#migrate-a-config-from-version-1-to-version-2)
- [React to changes and run the event loop](#react-to-changes-and-run-the-event-loop)
- [Edit with autosave](#edit-with-autosave)
- [Add an Apply and Cancel dialog](#add-an-apply-and-cancel-dialog)
- [Know when the service holds your values](#know-when-the-service-holds-your-values)
- [React to a hand edit](#react-to-a-hand-edit)
- [Use the machine scope](#use-the-machine-scope)
- [Read a setting without any I/O](#read-a-setting-without-any-io)

## Declare groups, an enum and a colour

Nest a struct for a group, name an enum's values with `OneOf`, and give a colour
member no constraint:

```cpp
enum class Tool { kBrush, kPen };

struct PaintSettings {
  struct InitialStates {
    Tool initial_tool = Tool::kBrush;
    Colour color{0xFF0000};
    double stroke_size = 3.5;
  };
  std::string foo = "bar";
  InitialStates initial_states;
};

auto schema =
    Schema<PaintSettings>::Builder(2)
        .Key("foo", &PaintSettings::foo, MaxLength{64})
        .Group("initial-states", &PaintSettings::initial_states,
               [](auto &g) {
                 g.Key("initial-tool", &PaintSettings::InitialStates::initial_tool,
                       OneOf<Tool>{{Tool::kBrush, "brush"}, {Tool::kPen, "pen"}});
                 g.Key("color", &PaintSettings::InitialStates::color);
                 g.Key("stroke-size", &PaintSettings::InitialStates::stroke_size,
                       Range{0.5, 100.0});
               })
        .MigrateFrom(1, {Rename("tool", "initial-states/initial-tool")})
        .Build();
```

## Migrate a config from version 1 to version 2

When your data's shape changes, raise the version and declare how a config of
the old version becomes one of the new:

```cpp
.MigrateFrom(1, {Rename("tool", "initial-states/initial-tool")})
```

The service runs it when the new version's file doesn't exist yet. It never
changes the old version's file, and it never migrates backwards. The operations
are in the [reference](reference.md#migration-operations).

A step runs from the stored version upwards, one step after another. An operation
that fails leaves its keys at their defaults and the rest still run. A node no
operation handles and the schema doesn't know is kept.

## React to changes and run the event loop

Add a listener, put `EventFd()` in your own `epoll`, and call `Dispatch()` when
it is readable:

```cpp
config->OnChange([&](const PaintSettings &now, const ChangedKeys &keys) {
  if (keys.Contains("initial-states/color")) { Redraw(now); }
});

int loop = epoll_create1(EPOLL_CLOEXEC);
epoll_event event{.events = EPOLLIN, .data = {.fd = config->EventFd()}};
epoll_ctl(loop, EPOLL_CTL_ADD, config->EventFd(), &event);
for (;;) {
  epoll_event ready;
  if (epoll_wait(loop, &ready, 1, -1) > 0) { config->Dispatch(); }
}
```

- A listener runs only inside `Dispatch()`, once for each change, with the
  changed keys in schema order.
- A change event comes from another client's write, from a hand edit of the
  file, from the service's values arriving after `Open` returned, from a key the
  service rejected, and from a read that succeeds after failing. Your own `Edit`,
  `Save` and `Reset` make none.
- `EventFd()` is one descriptor for the Config's whole life. It is an `epoll`
  descriptor, so put it in your own `epoll`. It is readable while `Dispatch()` has
  work: a message, a reconnect, or a merged send that is due. `Dispatch()` never
  blocks.

## Edit with autosave

Call `Edit(fn)`. It calls `fn` once on a copy of the values. Each key `fn`
changed takes its new value when it is valid and keeps its old one otherwise. It
returns the key paths that kept their old value. The keys it applies are one
change. An `Edit` that changes nothing sends nothing.

With `autosave` on (the default), `Edit` sends at once, at most one write every
50 ms; edits in that time are merged, the last value of each key winning.
`Reset()` is an `Edit` that sets every key to its default.

While you have an `Edit` the service hasn't answered, a change to that key from
elsewhere doesn't change `Get()`. Your value wins.

## Add an Apply and Cancel dialog

Open with `autosave = false`, so edits change `Get()` at once but are not sent:

```cpp
auto config = Config<PaintSettings>::Open(
    {.app = "org.solibre.paint", .name = "settings", .autosave = false}, *schema);
```

Call `config->Edit(...)` as the user changes a control. On Apply, call
`config->Save()`, which sends every `Edit` since the last `Save`. Unsaved edits
are discarded when the Config is destroyed, so a Cancel that closes the dialog
and drops its Config sends nothing.

## Know when the service holds your values

Call `Synced()`. It is true while the Config holds the values the service sent on
its current connection and the service has answered every write you sent. It is
false before the values arrive, while the service can't be reached and while a
merged send is due. Unsaved edits don't make it false.

## Open a config that never fails

`Config<T>::OpenOrInMemory(options, schema, lead)` gives a Config whatever
happens. When `Open` would refuse, it writes `lead`, the refusal's message and a
newline to standard error in one write, and gives an In-memory Config instead:
it keeps its values and its own edits in memory, makes no connection, is always
`Synced()`, has `EventFd()` of -1, and `Dispatch` calls no listener.

```cpp
auto config = Config<PaintSettings>::OpenOrInMemory(
    {.app = "org.solibre.paint", .name = "settings"}, *schema,
    "paint: cannot keep the settings config: ");
```

## Wait until the service holds your values

`config->AwaitSynced(deadline)`, with a `std::chrono::steady_clock` time point,
dispatches until `Synced()` or the deadline. It is for the start of a program, to
wait for the first values, and for its end, to wait for the last edits to be
answered. It never blocks past the deadline, and a signal does not end it early.

## Test against a socket of your own

Set `Options::socket_path` to the path of a socket, such as a scripted service
in a test, and `Open` and `OpenOrInMemory` connect there instead of to the
service's own. A path with no socket is an unreachable service.

```cpp
config::Options options{.app = "org.solibre.paint", .name = "settings"};
options.socket_path = socket;
```

## React to a hand edit

The file is KDL v2 and people may edit it:

```kdl
// Written by the config service: org.solibre.paint settings.
// Comments are not kept.
config schema=2 {
    foo "bar"
    initial-states {
        initial-tool "brush"
        color "#ff0000"
        stroke-size 3.5
    }
}
```

The service reads a hand edit again within a second, repairs what it finds (a
missing key gets its default, an invalid value is served as its default, a broken
file is moved aside to `<name>.broken-<timestamp>` and rebuilt), and sends your
listeners one change event. So you need nothing special: the listener from
[React to changes](#react-to-changes-and-run-the-event-loop) is called.
**A rewrite loses a file's comments and layout.** It keeps every node and value,
the unknown and invalid ones included.

## Use the machine scope

Set `Options::scope` to `Scope::kMachine` to share a setting between editions:

```cpp
auto config = Config<PaintSettings>::Open(
    {.app = "org.solibre.paint", .name = "settings", .scope = Scope::kMachine},
    *schema);
```

## Read a setting without any I/O

`config->Get().initial_states.stroke_size` is a plain member read of a value that
is always inside `Range{0.5, 100.0}`.
