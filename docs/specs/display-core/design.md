# Design: display-core

## Kind of software

Four kinds, keeping the conventions of `docs/specs/gui-toolchain/design.md`
and `docs/specs/console-shell/design.md` (stamps, `INSTALL_TO`, digests,
settings and flags files, `<bundle>-<layer>` test kinds, `check-lines.sh`
rules, the audit's Mull and edge lint):

- **OS components** (the OS components guide): the seat helper and the
  display core are system services, each a pure core with thin edges and one
  event loop at the edge; the helper is the small privileged half of a
  privilege split. The KDL parser is a pure library. The init's display
  supervision extends the init's C core, steps and sys edges.
- **Build tooling:** the display, helper, parser and native FreeType and
  HarfBuzz components, the edition and disk entries, the kernel options.
- **Test tooling:** the smoke test's QMP session (Bash) and the image tool
  `tools.imagecmp` (Python), scaled to scripts.
- **Gates:** the new checks in `scripts/check` and `scripts/audit`.

## Approach

The helper is a single-threaded `poll` loop over a listening
`SOCK_SEQPACKET` socket, one connection and a `signalfd`. A pure request
handler decides every reply through a device port; the sys edge does the
system calls. The core is a single-threaded `epoll` loop over the helper
connection, libinput, the DRM device, a `signalfd` and a `timerfd`. Its
pure `Session` turns input into scene changes and damage, and builds each
frame as a **draw list** of plain values that the CPU renderer draws into
one of two mapped dumb buffers, clipped to that buffer's damage. The DRM
edge presents the buffer with an atomic commit that sets the plane's
framebuffer and its `FB_DAMAGE_CLIPS`. Text is shaped and rasterized by the
text edge into glyph masks the draw list carries. The theme and settings
are parsed by our KDL library into a document the core validates. Init
gains a pure display supervisor beside the console supervisor, driven from
the same loop.

Alternatives considered:

- **A draw list** (`DrawList`, a vector of commands) as the renderer
  interface. Not chosen: virtual draw calls on a canvas, which leave nothing
  to inspect in a test and match neither gui.md's later "validated draw
  lists" nor a worker's output. User decision.
- **Blending in sRGB values as stored**, as most UI toolkits do: cheap, and
  the theme's colours come out exactly. User decision. Not chosen: blending
  in linear light, more accurate for edges and text weight but a
  conversion per pixel.
- **Atomic commits with `FB_DAMAGE_CLIPS`**, so a flip and its damage are one
  call (R27, R30). Not chosen: legacy `SETCRTC`, `PAGE_FLIP` and `DIRTYFB`,
  whose flip uploads the whole buffer on virtio-gpu; it is the fallback if
  the spike finds atomic refused.
- **Two buffers, drawing only while no flip is pending.** Not chosen: three
  buffers, which only help a renderer faster than the flips.
- **One folder per program** (`display-core/`, `seat-helper/`), each with
  its layers inside, plus `shared/` for the seat facts both use (the
  protocol, the runtime folder's names, the screen-device rule), so each
  is written once and scene-workers can add a third program beside them.
  Not chosen: the core's layers at the bundle root; a copy in each
  program.
- **The helper resolves paths with its own walker** (`ResolveDevicePath`).
  Not chosen: libudev's `core/syspath` `ResolveSyspath`, which lives in
  another bundle (the helper would then link or compile libudev code,
  against R8 and `seat-escape`) and has other rules: it fails with
  `EINVAL` outside one root and maps a `/sys/` alias, where the `open`
  table needs the longest existing prefix anywhere, then `EACCES` or
  `ENOENT`.
- **An unversioned seat protocol.** Both programs come from one bundle in
  one edition, and the edition is fixed for a boot
  (filesystem-hierarchy's `solibre.edition=`), so a core never meets a
  helper of another build. scene-workers replaces it with the generated,
  versioned protocol (R54). Not chosen: a version field or a `hello`
  exchange now.
- **The kernel keeps the open inside the devices folder.**
  `ResolveDevicePath` refuses, before it reads anything there, a place its
  walk reaches that is neither in the folder nor above it (a `..` in the
  request or in a link, or a link's target), and `Open` uses `openat2`
  beneath a descriptor for the folder, so a mistake in the text checks still
  can't open anything outside. Not chosen: text checks alone, which the
  helper, running as root, would have to get right for every input; and
  refusing every `..` in the request, which the walk's rule makes no safer.
- **The helper checks a device before opening it** (`lstat`, then the sysfs
  class), then opens with `openat2` (`RESOLVE_NO_SYMLINKS`, see above) and compares `fstat`'s `st_rdev`, so
  no unlisted device is ever opened (opening some, such as a watchdog, has
  effects) and a swap between check and open is caught. Not chosen: open,
  then check.
- **KDL as a static archive**, `src/internal/org.solibre.kdl/`, linked into
  `display-core`, so the edition gains no library (R47) and later consumers
  link the same archive. Not chosen: sources inside the display bundle.
- **Offline references committed as PNG**, decoded to PPM under `build/obj`
  by `tools.imagecmp`, so the C++ test compares in-process (Mull sees the
  result) with no inflate code in C++, and one codec serves the smoke test
  too. Not chosen: committed PPM, which reviewers can't view; an inflate
  in the C++ test support.
- **The smoke comparisons in one long-lived container** (`docker exec` per
  poll) to keep Q5. Not chosen: `docker run` per poll.
- **QEMU screendumps as PPM**, QEMU's default format. Not chosen: PNG,
  which needs a QEMU built with libpng.

## Components

`<D>` is `src/services/org.solibre.display`. All C++ is in namespace
`solibre::display` (`solibre::kdl` for the parser), compiled with
gui-toolchain's flags. The parser compiles with `-I` of its bundle folder;
each display program with `-I` of its own folder and of `<D>`, so a file
names another layer of its program as `"<layer>/<file>.h"` and a shared
header as `"shared/<file>.h"`.

### KDL parser: `src/internal/org.solibre.kdl/`

- **Job:** R55.
- **Depends on:** the C++ standard library only.
- **Interface:** `kdl.h` (the one public header, included as `<kdl.h>`):
  `Value` (`std::variant` of string, `Number`, bool, null, with an optional
  type annotation), `Number` (its source text, a `double`, and whether it is
  an integer), `Node` (type annotation, name, arguments, properties in
  order, children, whether it had a children block, its line and column),
  `Document` (the top nodes). `Parse(std::string_view) ->
  std::expected<Document, ParseError>`, where `ParseError` holds line,
  column (code points) and problem, and `Message()` gives R55's line.
  Nesting deeper than 64 is the problem `nested too deeply`, so recursion is
  bounded. `core/`: `utf8`, `lexer`, `parser`, each `.cc` with its test.
- **Build:** objects in `build/obj/kdl/` (target flags) archived into
  `libkdl.a`; the native tests compile the sources as a test kind.

### Shared seat facts: `<D>/shared/`

- **Job:** R54, R6's layout, and the facts both programs use, written
  once: the screen and event device rules (R4, R10) and the runtime
  folder's names (R2, R9, R31).
- **Depends on:** the C++ standard library only (a pure layer).
- **Interface:**
  - `interface.h`: `Interface`, the base of a pure port (polymorphic, never
    copied or moved). The display core's own ports, `Renderer` and
    `TextShaper`, write the same rule out, as `core/` includes only the
    standard library and `<kdl.h>`.
  - the seat protocol is not here: `protocol/seat.h`, generated from the
    `seat` schema, and `shared/transport.h` carry it, and scene-workers' design
    gives their interface.
  - `devices.h`: `IsScreenDevice(subsystem, sysname)` (subsystem `drm`,
    sysname `card` and digits) and `IsEventDevice(subsystem, sysname)`
    (the spec's event device); `DeviceKind {kScreen, kInput}`;
    `ScreenNumber(sysname) -> std::optional<unsigned>` and
    `OrderScreens` over `(sysname, devnode)` pairs, by that number (R10).
  - `runtime_layout.h`: the [Runtime folder](spec.md#runtime-folder) table
    as data (relative path, kind, owner, group, mode), given the `display`
    ids, with the helper socket's and `frame-times`' relative paths named
    from it.

### Seat helper: `<D>/seat-helper/`

- **Job:** R1 to R8, Q4.
- **Depends on:** `core/` on `shared/` and the standard library; `sys/` on
  them, libc and the kernel's UAPI headers; `<solibre/paths.h>` and
  `<solibre/identities.h>` in `main.cc` only.
- **Interface:**
  - `core/policy.h`: one function per row of the `open` table:
    `CheckFlags(u32)` (row 1); `ResolveDevicePath(path, const LinkReader
    &)` gives the resolved path, `EACCES` or `ENOENT` (rows 2 and 3),
    walking components over a `LinkReader` port with at most 40 links;
    `IsAllowedDevice(const DeviceFacts &) -> std::optional<DeviceKind>`
    (row 4: a character device whose char link resolves to a device
    `shared/devices.h` allows, and which kind it is).
  - `core/connection.h`: `class Connection`, over a `DeviceOps` port that
    gives only facts and descriptor actions: it is a `LinkReader`, plus
    `Describe(path) -> std::expected<DeviceFacts, int>` (the path, whether
    it is a character device, `st_rdev`, and the subsystem and sysname its
    `<kernel>/dev/char/<major>:<minor>` link resolves to, if any),
    `Open(Handle, const DeviceFacts &, DeviceKind, flags) ->
    std::expected<int, int>` (a descriptor the port owns, lent until
    `TakeBack`) and `TakeBack(Handle) -> std::optional<TakeBackFailure
    {path, errno}>`. `Handle(const Request &)` applies
    the `open` table's rows in the spec's order through `policy.h` and the
    64 limit, and gives a `Reply` and, for `open`, the descriptor to send. It holds at
    most 64 handles, numbered from 1 and never reused (R4, R5), and no
    descriptor. `TakeBackAll()` (R7). Both give back every
    `TakeBackFailure` the port reported.
  - `core/messages.h`: R2's texts, the helper's fatal-error line and the
    non-fatal `cannot take back` line.
  - `sys/`: the socket calls of `kit/seqpacket.h` (`Bind` with the socket's mode and group, which needs
    `CAP_CHOWN`, and `Listen`, which needs nothing; `accept4`, `SO_PEERCRED`,
    `recvmsg` with `MSG_TRUNC` and `MSG_CTRUNC` that closes any received
    descriptor, `sendmsg` with `SCM_RIGHTS`, `MSG_NOSIGNAL` and `MSG_DONTWAIT`, so a reply that
    can't be sent at once ends the connection, R3); `lookup`
    (the `LinkReader` and `Describe` beneath a root folder descriptor:
    `lstat`, the char device's link, its `subsystem` link and sysname);
    `device_ops` (`DeviceTable`, the `DeviceOps` implementation: it owns
    each opened descriptor as a `UniqueFd` with its `DeviceKind` and path,
    keyed by handle; `Open` with `openat2` beneath a descriptor for the devices folder (`RESOLVE_BENEATH | RESOLVE_NO_SYMLINKS | RESOLVE_NO_MAGICLINKS`, so the kernel keeps the open inside the folder), `O_CLOEXEC | O_NOCTTY`, the
    `st_rdev` check, and no `SET_MASTER` (the first opener is master, and
    without `CAP_SYS_ADMIN` a later one could not become it); `TakeBack`
    with `EVIOCREVOKE` for `kInput` or `DRM_IOCTL_DROP_MASTER` for
    `kScreen`, checking the result and reporting a failure with the path
    and errno, then `close` either way. Without `CAP_SYS_ADMIN`,
    `DROP_MASTER` passes only because the helper opened the file, which
    the kernel keys a file that was master to; its destructor takes back
    every descriptor it still holds); `runtime_folder`
    (`MakeRuntimeFolder(root fd, layout)`, R2, with `openat`, `mkdirat`,
    `fchownat` and `fchmodat`, never following a link); `privileges`
    (`DropPrivileges()`, R8: `PR_SET_NO_NEW_PRIVS`, `PR_CAPBSET_DROP` for
    every capability, the ambient set cleared, then `capset` to empty);
    `stop` (`WatchSignals()`: blocks `SIGTERM` and `SIGCHLD` and gives a
    `signalfd` for them; `TakeSignals(fd)` reads which arrived); `server` (`Serve(listener, stop fd, display uid, DeviceOps &)`:
    the `poll` loop of R3, R6 and R7; on the stop fd it shuts the
    connection down before `TakeBackAll`, so the core sees the helper gone
    before any of its devices fails; it prints each `TakeBackFailure` as
    the `cannot take back` line and carries on; the signal fd is
    `WatchSignals`'s, in the program and in tests).
  - `main.cc`: `WatchSignals`, makes the runtime folder,
    `Bind`s the socket, `DropPrivileges`, `Listen`s, serves, then removes the socket and exits 0
    (R7).

### Display core: `<D>/display-core/core/`

- **Job:** the core's rules: R10's and R11's choice, R14's choice of
  keymap names, R15, R16's coalescing, R17's validation, R18, R21 to R25,
  R27's damage, R29's decisions, R30's order, R31's text.
- **Depends on:** the C++ standard library and `<kdl.h>`.
- **Interface:**
  - `geometry.h`: `PointF`, `RectF`, `PixelRect`; `Region` (at most 16
    `PixelRect`s, which may overlap, as the spec's [Damage](spec.md#damage)
    bounds them: `Add` drops a rectangle inside one held and replaces the
    held ones inside it, and a 17th makes one bounding rectangle;
    `Intersect`, `Rects`, `Covers(PixelRect)`, and `Area()`, the pixel
    count of the rectangles' union, overlaps counted once),
    `RoundOut(RectF)`, and
    `ToDevice(RectF, double scale)`. A frame drawn once per rectangle gives
    the same pixels where they overlap, since each starts from the opaque
    background.
  - `colour.h`: `Colour` (straight RGBA bytes), `ParseColour`.
  - `roles.h`: one enum per kind of token, `ColourRole`, `RadiusRole`,
    `SpacingRole` and `FontRole`, each with its role names: the one list
    R17, the scene and the text edge share.
  - `theme.h`: `Theme` (each variant's colours, radii, spacings, fonts as
    `FontToken {name, FontRef {bundle, file}, size, weight}`, durations,
    roles); `LoadTheme(std::string_view text) -> std::expected<Theme,
    ThemeError>` parses the file's text and checks it, role names against
    `roles.h`, in [Theme file](spec.md#theme-file)'s order, a `ThemeError`
    being the parser's message or a `<where>` and problem; `ResolvedTheme
    Resolve(const Theme &, Variant)`, a `ResolvedTheme` holding arrays
    indexed by the role enums, so it can't lack a role.
  - `settings.h`: `ReadKeyboardSettings` and `ReadDisplaySettings`, from the
    file's text or its absence, each giving the values and an optional
    `<problem>` (R14, R25).
  - `glyphs.h`: `GlyphMask` (size, bearing, coverage bytes), `GlyphRun`
    (positioned masks, each a `std::shared_ptr<const GlyphMask>`, so a run
    and any draw list holding it own their masks; ascender, descender,
    advance), and the port `class TextShaper { virtual GlyphRun
    Shape(FontRole, std::string_view) }`.
  - `draw_list.h`: the renderer interface (R26): `DrawList`, a vector of
    `std::variant<FillRect, FillRoundedRect, StrokeRoundedRect,
    FillPolygon, StrokePolygon, DrawGlyphs>` in device pixels, each with
    its colour, clip and `Bounds()`, the `PixelRect` it can touch;
    `PixelTarget` (a `std::span<std::uint32_t>`,
    width, height, stride in pixels, XRGB8888); and `class Renderer {
    virtual void Render(const DrawList &, const Region &clip, PixelTarget
    &) }`.
  - `scene.h`: `SceneLayout Layout(ScreenGeometry, const ResolvedTheme &,
    TextShaper &)`, a `ScreenGeometry` being the screen's pixels and the
    scale, which gives the logical size ([The scene](spec.md#the-scene)'s
    boxes, in device pixels); `SceneState` (variant, field text, button
    state; `Session` keeps whether a press began over the button);
    `DrawScene(DrawList &, …)` for the scene and `DrawCursor`, which
    puts the hotspot on the device pixel holding the pointer (its position
    rounded down), so the cursor's two commands differ between frames only
    by a whole-pixel offset; the cursor's damaged bounds use the same
    pixel.
  - `text_field.h`: R23's printable rule, the 64 code point limit and
    BackSpace over UTF-8.
  - `pointer.h`: R15's motion, absolute mapping and clamping.
  - `input_events.h`: `InputEvent`, `std::variant<KeyPress {text,
    backspace}, KeyRelease, PointerMotion {dx, dy}, PointerAbsolute {x, y}
    (0 to 1), PointerButton {left, pressed}>`.
  - `damage.h`: `DamageTracker(buffer count, screen)`: `Add(Region)`,
    `ForBuffer(i)` (R27's union since buffer `i` last held a frame, the
    whole screen at first), `ForKernel()` (the changes since the frame on
    screen), `Drawn(i)`.
  - `output.h`: R10's and R11's choice over plain values: `ModeInfo
    {width, height, preferred}`, `ConnectorInfo {connected, modes}`,
    `ScreenInfo {holds master, connectors}`; `ChooseScreen(std::span<const
    ScreenInfo>) -> std::optional<Choice {screen, connector, mode}>`: the
    first screen holding master with a connected connector with a mode,
    and that connector's preferred mode, else its first.
  - `session.h`: `class Session`, made from the screen size, scale, theme
    and a `TextShaper &`: `Handle(InputEvent)` applies R15, R21 to R23 and adds
    [Damage](spec.md#damage); `WantsFrame()`; `BuildFrame(buffer) ->
    Frame {DrawList, Region clip, Region kernel, bool full}`, `full` being
    the spec's full frame: `clip.Area()` more than half the screen's
    pixels, so a burst's bounding rectangle counts by its size;
    `FrameShown(buffer)`.
  - `frame_stats.h`: `FrameStats`: `Record(full, milliseconds)`, which
    rounds to tenths of a millisecond and counts each kind's samples in a
    `std::map<std::int64_t, std::uint64_t>` from tenths to frames, so
    nearest rank walks the map and the maximum is its last key; `Text()`
    ([Frame times](spec.md#frame-times)); `Attempted(now, bool written)`
    after every write, failed or not; and `NextWrite(now) ->
    std::optional<time>` (within 1 second of a frame, no sooner than 1
    second after the last attempt, none while every frame drawn has been
    written).
  - `frame_pump.h`: `FramePump` over a `Session &` and `FrameStats &`,
    holding whether a flip is pending and the next back buffer, 1 at first
    since `Screen::Start` shows buffer 0 (R29, R30):
    `AfterInput()`, `AfterFlip(now)`, `AfterTimer(now)` and
    `AfterPresent(buffer, full, milliseconds, now)` each give a `PumpStep
    {std::optional<buffer> draw, bool write_stats, std::optional<time>
    timer}`: draw only when the session wants a frame and no flip is
    pending, write when the timer is due, arm the timer from `NextWrite`.
  - `messages.h`: every core text of [Messages](spec.md#messages) and the
    theme's.

### CPU renderer: `<D>/display-core/render/`

- **Job:** R26, R27's "writes no pixel outside", R28, R41.
- **Depends on:** `core/` and the standard library.
- **Interface:** `class CpuRenderer : public core::Renderer`. It draws
  every command clipped to the region and its own clip, with coverage
  anti-aliasing for edges between pixels (R25), signed-distance coverage
  for rounded corners and borders, scanline coverage for a polygon's fill,
  the distance of each pixel's centre from the outline (with round joins)
  for a polygon's stroke, and source-over blending of straight colours in sRGB values (see
  [Approach](#approach)). Glyph masks are blended by their coverage.
  `Counts()` gives a read-only `RenderCounts {commands dispatched, masks
  built}` for the last `Render`, so tests can see the fast paths below.
- **What keeps it inside Q3** (each is required; the spike lacked the
  first two, the mask runs of the third and `Region`'s bound, and its
  scale 1 `partial` p95 had about 8% headroom):
  - **Per rectangle, only the commands that reach it:** `Render` draws the
    clip's rectangles in turn (`Region::Add` has already dropped any
    inside another) and, for each, skips every command whose `Bounds()`
    miss it before dispatching, so a frame's cost follows its damage, not
    the draw list's length. A dispatched command loops only over the
    intersection of its `Bounds()`, its clip and the rectangle.
  - **The cursor as masks:** the renderer keeps the coverage mask of the
    last `FillPolygon` and the last `StrokePolygon` it drew, built over the
    whole polygon, unclipped, and keyed by its points relative to the
    first point's whole pixel, that point's fraction and the width. A
    command whose key matches at another whole-pixel offset reuses the
    mask, as the cursor's two do after the first frame (`DrawCursor`), and
    a mask is blended as a glyph mask is. No polygon is sampled per pixel
    on those frames.
  - **Solid rows:** a run of pixels with full coverage in an opaque colour
    is a row fill, with no blend: fills, rounded-rectangle interiors, a
    border's straight sides, and the runs of 255 in a glyph or cursor mask
    row, found by scanning the row. In a row a rounded corner crosses,
    only the pixels the curve crosses are sampled, and the span between
    them is a solid row.
  - **Integer blending:** coverage and alpha are 0 to 255, and a product
    is divided by 255 with shifts (`(x + 128 + ((x + 128) >> 8)) >> 8`).
    Floating point is used only for the coverage of a pixel that a corner,
    a border's curve or a polygon's edge crosses, and for building a mask;
    never for a blend, a solid row or a mask's pixel.

### Text: `<D>/display-core/text/`

- **Job:** R17's font loading, R19.
- **Depends on:** `core/`, FreeType and HarfBuzz.
- **Interface:** `Fonts::Load(fonts, scale, FontLocator)`, `fonts` being
  the two `FontToken`s indexed by `FontRole` (fonts don't change with the
  variant), gives `std::expected<Fonts, FontError>` (the token's name,
  path and FreeType's error string). `FontLocator` maps a `FontRef` to a path: the hierarchy in
  the program, the vendored fonts in tests. `Fonts` implements
  `core::TextShaper`: a face per font role at size × scale, `wght` set from
  the weight on variable fonts, unhinted, anti-aliased; it shapes left to
  right on every call and caches only masks, by role and glyph id, so the
  cache is bounded by the two faces' glyph counts. Each library
  handle is a `std::unique_ptr` with its destroy function.

### System edges: `<D>/display-core/sys/`

- **Job:** R9, R11, R13's descriptors, R20's signal, R27's kernel
  rectangles, R30, R31's file.
- **Depends on:** `core/`, `shared/`, libc, the kernel's UAPI headers (DRM
  included), `<solibre/paths.h>`.
- **Interface:**
  - `output.h` (`PrintError`); `kit/clock.h` (monotonic milliseconds) and
    `UniqueFd` (`kit/unique_fd.h`) are the service kit's.
  - `seat_client.h`: `SeatClient::Connect(path, RetryPolicy, Waits *)` (100 ms,
    5 s in the program; `Waits`, the clock and the sleep, which a test replaces,
    is the system's when null); `Open(path, flags) -> std::expected<SeatDevice, int>`,
    a `SeatDevice` being a move-only `{UniqueFd, handle}` the caller owns
    and gives back with `Close(SeatDevice)`; `OpenRestricted(path, flags)
    -> std::expected<int, int>` and `CloseRestricted(int)` for libinput's
    callbacks alone, through a descriptor-to-handle map that holds only
    libinput's devices; `OnReadable() -> bool`, which reads the socket,
    sets the lost state on a hang-up or end and returns it; `Lost()` and
    `Fd()` for the loop.
  - `drm.h`: `Screen::Read(int fd) -> std::expected<Screen, int>`, which
    borrows the descriptor of a `SeatDevice` the caller keeps for the
    `Screen`'s life, and `Info() -> core::ScreenInfo` (whether it holds
    master, its connectors and modes, as read from the kernel);
    `Start(connector, mode)` makes two dumb buffers, each mapped and given
    a framebuffer, checks the mode blob, clears buffer 0 and shows it with
    a blocking `ALLOW_MODESET` commit, so a failure there is
    `cannot set the mode` (R11); `Target(i) -> core::PixelTarget`;
    `Present(i, const core::Region &kernel)` (the atomic commit,
    non-blocking, with a flip event); `ReadEvents() -> int`, the number
    of flip events read, each passed to `FramePump::AfterFlip`; `Screen`
    keeps no pending-flip flag.
  - `files.h`: `ReadSmallFile(path, limit) ->
    std::expected<std::optional<std::string>, int>`; `ReplaceFile(dir fd,
    name, text)` (write `<name>.new`, rename).
  - `kit/event_loop.h`: `EventLoop` over `epoll`, a `signalfd` for `SIGTERM` (which
    `main.cc` blocks before anything else, so a `SIGTERM` during start
    waits for the loop and the core exits 0, R20) and a `timerfd`: `Watch(fd, handler)`, `ArmTimer(at)`, `Run()` until a
    handler stops it.
  - `locations.h`: the theme, settings, runtime folder, helper socket and
    font paths, from `paths.h` formats, `shared/runtime_layout.h`'s names
    and the bundle macros.

### Device libraries: `<D>/display-core/devices/`

- **Job:** R10's listing, R12, R14's compile and shared state.
- **Depends on:** `core/`, `shared/`, `sys/` (the seat client), our
  libudev, libinput, xkbcommon.
- **Interface:** `ListScreens()` (gathers the `(sysname, devnode)` pairs
  `shared/devices.h`'s `IsScreenDevice` accepts and orders them with its
  `OrderScreens`); `Input::Open(SeatClient &,
  Keymap &)`: libinput's udev backend on `seat0`, whose `open_restricted`
  and `close_restricted` call the seat client (R12), and `Read() ->
  std::expected<std::vector<core::InputEvent>, int>`, which dispatches
  libinput and gives its events, or `libinput_dispatch`'s errno;
  `Keymap::Compile(KeyboardSettings)` and
  `Key(keycode, pressed)`, over one `xkb_state` for every keyboard (R14).
  `Compile` sets xkbcommon's log level to critical, and `Key` asks xkbcommon
  for the size of a key's text before it reads it. The libraries give no
  errno, so `ListScreens`, `Input::Open` and `Compile` give `std::string`
  descriptions, which the composition puts in a `FatalMessage`.

### Composition: `<D>/display-core/display.cc`, `main.cc`

- **Job:** R9 to R20 and R29 to R31 wired together.
- **Interface:** `RunDisplay()` reads the settings and theme files and
  gives their text to the core, loads the theme and then the fonts, before it
  connects to the helper (a bad font or theme exits before the screen is
  touched),
  opens every screen and keeps the `SeatDevice` of the one `ChooseScreen`
  picks for the core's life, giving back the rest with `Close` once their
  `Screen` is gone, compiles the keymap, opens input, then runs the loop:
  drain input into the `Session`, and on input, a flip event and the
  timer, do what `FramePump`'s step says (render into its buffer with its
  damage and present, timed from before `BuildFrame` to `Present`'s
  return, the value given to `AfterPresent`; write the stats and tell `Attempted`; arm
  the `timerfd`); on the helper fd, `OnReadable()`; after each
  `Input::Read`, `Lost()` (set by a libinput callback that found the
  helper gone; no socket call); exit 1 on `Lost()`, 0 on `SIGTERM`. When
  a `Present` fails or `Input::Read` gives an errno, it calls
  `OnReadable()` first and prints `lost the seat helper` if the helper is
  gone. Both files include only our layers' headers. `main.cc`
  maps the outcome to a message and the status.

### Display bundle files

- **Job:** R47, R50, R57.
- `manifest.kdl`; `themes/solibre.kdl`, the shipped theme with every role
  of [The scene](spec.md#the-scene) and Inter fonts; `display.kdl`
  (`display scale=2`).

### Init: `src/commands/org.solibre.init/`

- **Job:** R32 to R37 and R59's call, in C99.
- **Interface:**
  - `core/services.c`, which replaced `core/display.c`: a table of rows
    with their pids, last starts and counts of quick ends, the display's
    two being rows that fail their group. `services_next(s, now, &which,
    &wait_ms)` gives `START` (helper before core, no sooner than 1 s after
    its last start), `SIGNAL` (after a display failure, each one running),
    `RELEASE` (the failed group, none running), or `WAIT`.
    `services_started`, `services_start_failed`, `services_ended(s, pid,
    now)` (which says whether the pid was a row's and whether this end is a
    display failure), `services_signalled`, `services_released`,
    `services_stop` (R37).
  - `core/supervisor.c`: `supervisor_hold(sup, name)` and
    `supervisor_release(sup, name)`. A held slot isn't started and isn't
    given up (R32, R36).
  - `steps/services.c`, which replaced `steps/display.c`: each start as a
    service start (R1, R13) with the
    paths and ids from the macros and `identities.h`, R34's and R35's
    lines, the signal, and the release: `console_flush_input("tty1")`
    when `tty1` is a console, then `supervisor_release`.
  - `steps/console-shells.c`: the loop asks both supervisors, waits for
    the earlier, gives each ended pid to `services_ended` first, and calls
    `services_stop` on shutdown. Without `poweroff` it holds `tty1`, calls
    `pid1_disable_cad()` (printing R59's line on a failure) and starts the
    display.
  - `sys/pid1.c`: `pid1_signal(pid, sig)`, so it stays the only caller of
    `kill`, and `pid1_disable_cad()` (`reboot(RB_DISABLE_CAD)`, returning
    the negative errno), so it stays the only caller of `reboot`. `sys/console.c`: `console_flush_input(name)` (`tcflush` with
    `TCIFLUSH`).

### Build: the Makefile, `scripts/mkdisk.sh`, `vendor/`

- **Job:** R47, R48, R56, R57, R42's `update-references`.
- **Interface:**
  - Constants: `DISPLAY_BUNDLE`, `KDL_BUNDLE`, `SEAT_HELPER_COMMAND`,
    `DISPLAY_CORE_COMMAND`, `DISPLAY_FILES` (both programs, `manifest.kdl`,
    `themes/solibre.kdl`), and `INIT_CPPFLAGS` gains the display's bundle
    and both command names.
  - Stamp rules, each with its work folder: `kdl` (`build/obj/kdl/`,
    `libkdl.a`); `seat-helper` (`build/obj/seat-helper/`: the `.cc` files
    of `<D>/seat-helper/` and `<D>/shared/`, linked with libc++ only);
    `display` (`build/obj/display/`: the `.cc` files of
    `<D>/display-core/` and `<D>/shared/`, linked as gui-check is, with
    the Links of
    [Edition layout](spec.md#edition-layout), libevdev and mtdev as
    link-only, and `libkdl.a`). Objects follow the toolchain's and Links'
    digests and a flags file, as gui-check's do; the theme and manifest are
    copied with `INSTALL_TO`. `_lint-display` lints the display's library
    edges for the audit.
  - `freetype-native` and `harfbuzz-native` (R56): the `meson_library`
    template gains a native variant with a generated Meson native file
    (`clang-18`, `native-cxx.cfg`, `-stdlib=libc++`), the same options, and
    prefixes in `build/obj/<component>-native/`, on the pin, the fragment,
    their settings file and `libcxx-native`'s stamp. Only test programs
    depend on them.
  - Test kinds, with layers named by their folder under `<D>`:
    `kdl-core`; `display-shared` (`shared`); `display-core`
    (`display-core/core`); `display-render` (`display-core/core`, `text`,
    `render`); `display-text` (`display-core/core`, `text`);
    `display-sys` (`display-core/core`, `sys`); `seat-core` and `seat-sys`
    (`seat-helper/core`, then `sys`). `CXX_ALSO_<kind>` adds
    `src/internal/org.solibre.kdl/core/*.cc` to the `display-` kinds and
    `<D>/shared/*.cc` to `display-sys`, `seat-core` and `seat-sys`, and
    `CXX_LIBS_<kind>` the native FreeType and HarfBuzz (include, link and
    runpath) to the text and render kinds.
  - `update-references`: builds `display-render/test_cpu_renderer`, runs it
    with `WRITE_REFERENCES=<folder>`, then `python -m tools.imagecmp
    encode` into `src/services/org.solibre.display/tests/references/`; the same run
    writes `tests/smoke/references/scene-boxes.txt` (R42). The test
    reads PPMs that `python -m tools.imagecmp decode` makes from those PNGs
    under `build/obj/references/`.
  - `STAGE_EDITION` stages `services/org.solibre.display/` and `themes/`;
    `EDITION_INPUTS` adds the bundle's files.
  - `mkdisk.sh` gains a main-partition file map, as the ESP has one
    (`<file> <place> <mode>`); `MAIN_DIRS` gains R58's folders from
    `machine_settings_bundle`, and `DISK_INPUTS` the settings file (R57).
  - `vendor/test-data/dev.kdl.spec/get.sh`: kdl-org/kdl's `2.0.0` tag
    archive by SHA-256 (it is unsigned).

### Kernel and QEMU: `config/kernel.config`, `scripts/qemu.sh`

- **Job:** R38, R39, R40, R59's option.
- **Interface:** the virtio-gpu, xHCI, USB HID and HID generic options the
  spike lists, and `CONFIG_MAGIC_SYSRQ_DEFAULT_ENABLE=0x0` (hex, as the
  merged config writes it, since `check-kconfig.sh` matches whole lines). `qemu.sh` adds `-device qemu-xhci -device usb-tablet` to
  every boot; its window mode adds the QEMU display option that hides the
  host pointer over the window (R40), as `-display cocoa,show-cursor=off`; `--screen` adds `-display none` and virtio-gpu, with id `gpu0`, at that size;
  `--qmp <base>` adds `-chardev pipe,id=qmp,path=<base>` and `-mon
  chardev=qmp,mode=control`.

### Smoke test: `scripts/smoke-test.sh`, `scripts/smoke-display.sh`, `scripts/qmp-session.sh`

- **Job:** R43 to R45, Q3, Q5.
- **Interface:**
  - `qmp-session.sh` (sourced, as `serial-session.sh` is): `qmp::open`
    (the greeting, `qmp_capabilities`), `qmp::execute <json>` (waits for
    the `return` or `error` line, skipping events), and `qmp::screendump`,
    `qmp::key`, `qmp::move_abs`, `qmp::move_rel`, `qmp::button`, which
    take an optional device id. That id is the graphics device's (`gpu0`),
    never a keyboard's: QMP sends a key to the keyboards bound to that device
    with `display=`, and a key with no id to the newest unbound keyboard
    (the PS/2 one while nothing is hotplugged unbound).
  - `smoke-display.sh` (sourced): the [Smoke test](spec.md#smoke-test)
    rows' step functions; `screen_matches <reference> <limit>
    [compare option…]` polls screendumps into the scratch folder and runs
    `python -m tools.imagecmp compare` by `docker exec` in one container
    started before the first display step, keeping the last dump as
    `build/smoke/<name>.png` on failure (R44) and writing references under
    `UPDATE_REFERENCES=1` (R42). `relative move` uses `--only`, the other
    region rows `--region`. The button's and field's boxes come from
    `tests/smoke/references/scene-boxes.txt`, the cursor's from the
    spec's polygon. `keyboard hotplug` depends on a delay: events from two
    keyboards are read in no fixed order, and Shift's state can't be seen
    until `y` lands, so it waits 1 second after the Shift press on `gpu0`
    and 1 second after `y`, before the Shift release.
  - `smoke-test.sh`: each boot on its own fresh scratch copy of the image
    (R43); the UEFI boot's `--screen 1280x800 --qmp`, the new
    `SESSION_STEPS` entries, and the whole-log check; then a second UEFI
    boot with `--screen 2560x1600 --qmp` whose steps are `frame time at
    scale 2` (the `frame time` step function given a factor of 2 for its
    points and boxes, and Q3's scale 2 limits) and `powers off`, with the
    same whole-log check; then the direct boot, last (R43, Q3).

### Image tool: `tools/imagecmp/`

- **Job:** R42, R44's comparison, the offline references' decode.
- **Depends on:** the standard library (`zlib`, `struct`).
- **Interface:** `python -m tools.imagecmp compare <image> <reference>
  [--region x,y,w,h]… [--only x,y,w,h]…` (exit 0 on a screen match, 1
  otherwise, with the share of matching pixels): `--region` adds every
  pixel of its rectangle to the whole image's 99.5%, and `--only`
  compares only inside its rectangles, every pixel of them; `decode <png> <ppm>`; `encode <ppm> <png>`.
  Modules `ppm.py` (P6), `png.py` (8-bit RGB, non-interlaced, all five
  filters on read), `compare.py`.

### Gates and tests

- **Job:** [Testing](#testing), [Boundary rules](#boundary-rules), Q1, Q2,
  Q4, Q6.
- **Interface:**
  - `scripts/check`: `CXX_FOLDERS` and `CXX_INCLUDES` gain the display and
    KDL folders; `.clang-format` symlinks in the four new C++ folders; the
    gate lints all C++ but the display's library edges
    (`display-core/devices/`, `display.cc`, `main.cc`), with the native
    FreeType and HarfBuzz include folders for `display-core/text/`; the new
    `check-lines.sh` rules; `seat helper size` (Q4:
    `scripts/count-code-lines.sh` over `<D>/seat-helper/` and
    `<D>/shared/`, at most 1,600, counting every line that is not blank or
    a comment line); `# No guide` lines for `*.kdl` themes and settings, `*.png`,
    `*.ppm` and the fuzz corpora.
  - `scripts/audit`: `c++ edges` adds `_lint-display`; `seat imports` runs
    `scripts/check-seat-imports.sh` on `seat-helper`, whose allowlist
    includes `prctl` and `capset` for `DropPrivileges`; `fuzz` runs `make
    _fuzz`, which builds the generated decoders' harnesses (scene-workers Q2)
    and `src/internal/org.solibre.kdl/tests/fuzz/fuzz_parse.cc` (over `Parse`) with `-fsanitize=fuzzer-no-link,address,undefined`, linked
    with the driver's `libclang_rt.fuzzer` archive and `libstdc++.so.6` after
    it (the archive is built against libstdc++, so `-fsanitize=fuzzer` alone
    fails to link against libc++), and the native runtime into `build/obj/fuzz/`, and runs each for 60 seconds
    (`-max_total_time=60`) from its committed `fuzz/corpus/<harness>/`
    (Q2); Mull, jscpd and
    lizard cover the new C++.
  - `gcovr.cfg` adds the display and KDL sources, leaving out the code Q1
    names ([Testing](#testing)).

### Documents

- **Job:** R51 to R53, R58, each edited in the commit of the part it
  describes: the README; console-shell's R25, R27, R28, R30, R36, Out of
  scope Ctrl-Alt-Del line, Edition layout and Smoke test; gui.md's Open
  items and Protocol; filesystem-hierarchy's R18, R20, R36,
  `make smoke-test` row and direct-boot assumption, each with a change log
  row.

## Boundary types

- **Core to helper:** the seat protocol's messages over `SOCK_SEQPACKET`,
  descriptors by `SCM_RIGHTS`; decoded by `protocol/seat.h`'s generated
  decoders on both sides. The peer's uid comes from `SO_PEERCRED`, never the message.
- **Kernel to helper:** `stat` results and link targets, turned into
  `DeviceFacts` (path, whether a character device, `st_rdev`, subsystem,
  sysname) in `seat-helper/sys/lookup`, which decides nothing;
  `seat-helper/core/` applies every check.
- **Files to the core:** the file's text, given to `core/`, which parses
  it with `<kdl.h>` and validates it into `Theme`, `KeyboardSettings` and
  a scale.
- **Libraries to the core:** libinput and xkbcommon events into
  `InputEvent` in `devices/`; FreeType bitmaps and HarfBuzz positions into
  `GlyphRun` in `text/`, whose masks are shared and immutable;
  libudev devices into devnode paths.
- **Core to renderer:** `DrawList`, `Region` and `PixelTarget`, plain
  values; the draw list owns its glyph masks. **DRM to the core:**
  `ScreenInfo`, read in `sys/drm`. **Core to DRM:** the chosen connector
  and mode, a buffer index and the kernel's `Region`.
- **Init to the display:** a service start; ends by `SIGCHLD`.
- **QEMU to the smoke test:** QMP JSON lines and PPM files; the tool's exit
  status.

## Flows

- **Helper start** (R1, R2, R8): service start; runtime folder; `Bind`;
  `DropPrivileges`; `Listen`; serve.
- **Core start** (R9 to R14, R17, R18, R20, R25): block `SIGTERM`;
  settings, theme and fonts; connect (retrying); `ListScreens`; `open`
  and `Screen::Read` each; `ChooseScreen` over their `Info()`, `close` the
  rest; `Start` with the chosen connector and mode, which shows a cleared
  buffer 0; keymap; libinput, whose `open_restricted` calls go to the
  helper; the first full frame, into buffer 1.
- **An open request** (R3, R4, R6): `recvmsg` → `DecodeRequest` →
  `Connection::Handle` → `CheckFlags`, `ResolveDevicePath` over the port's
  links, the port's `Describe` → `IsAllowedDevice`, the 64 limit, the
  port's `Open` → reply with the descriptor.
- **Input to frame** (R15, R16, R21 to R23, R27, R30): libinput fd ready →
  `Input::Read` → `Session::Handle` adds damage → `FramePump::AfterInput`;
  given a buffer, `BuildFrame` → `CpuRenderer::Render` into it, clipped →
  `Present` with `ForKernel()` → `AfterPresent` records it and gives the
  timer; the flip event → `AfterFlip`; the timer → `AfterTimer` →
  `ReplaceFile` (R31).
- **Hotplug** (R12): libinput opens the new device through the helper;
  on removal `close_restricted` closes it and sends `close`, which revokes
  it.
- **Take-back** (R7): the connection ends, or `SIGTERM` → `shutdown` of
  the connection; then `TakeBackAll` → the port's `TakeBack` for each
  handle → `EVIOCREVOKE` or `DROP_MASTER` by its `DeviceKind`, a failure
  printed as `cannot take back`, then `close`.
- **Lost helper** (R9): the helper fd hangs up, or a reply read gives 0,
  or a `Present` fails or `Input::Read` gives an errno and `OnReadable()`
  finds the helper gone → `Lost()` → the loop prints and exits 1; inside a
  libinput callback the client sets the lost state and returns `-ENODEV`,
  and the composition sees `Lost()` after that `Input::Read`.
- **Machine keys** (R59): init, before starting the helper →
  `pid1_disable_cad()`; the kernel config has SysRq off from boot.
- **Init** (R32 to R37): the loop starts the helper, the core, then the
  shells; on ends restarts each after 1 s; on a display failure prints,
  signals, waits for both ends, flushes `tty1`, releases its slot.
- **Smoke** (R43): boot with `--screen` and `--qmp`; the display steps after
  `root listing after gui`.

## State and concurrency

- **Helper:** one thread. `Connection` owns the handle table. The
  `DeviceTable` owns each device's descriptor, as a `UniqueFd` with its
  `DeviceKind` and path, until its take-back, and takes back any left when it is
  destroyed, so no path leaves a descriptor open. The server owns the
  listener and the one connection, and closes extra connections at once.
- **Core:** one thread; libinput's callbacks run inside its dispatch on
  that thread. `Session` owns the scene state, pointer and
  `DamageTracker`; `FramePump` owns the pending-flip state; `Fonts` owns
  the mask cache, and each draw list shares the masks it carries;
  `CpuRenderer` owns the two polygon masks, and the composition keeps one
  renderer for the core's life; `SeatClient` owns the socket and libinput's descriptor-to-handle
  map; the composition owns the chosen screen's `SeatDevice` and gives it
  back after its `Screen` is gone; `Screen` borrows that descriptor and
  owns both buffers, their mappings and framebuffers, released in reverse
  order; libinput owns input descriptors
  between `open_restricted` and `close_restricted`. A buffer is drawn only
  when no flip is pending, so the shown buffer is never drawn into (R30).
- **Init:** single-threaded, as now; the display supervisor and console
  supervisor are plain structs in the loop's frame.

## Errors

- **KDL:** `std::expected<Document, ParseError>`.
- **Display core:** `core/` returns `std::expected` with a typed error
  (`ThemeError`, the parser's message or a `<where>` and problem) or a
  values-and-problem pair (settings); `text/` gives
  `FontError`; `sys/` and the helper's sys give `std::expected<T,
  int>` errnos, with the failing step named by the caller; `devices/` gives
  `std::expected<T, std::string>` descriptions, as libudev, libinput and
  xkbcommon give no errno. Only
  `display.cc` and `main.cc` turn errors into [Messages](spec.md#messages)
  lines (through `core/messages.h` and `sys/output.h`) and exit statuses.
  Allocation failure ends the process, as libc++ does without exceptions.
- **Helper:** request errors are errno replies; malformed messages end the
  connection; R2's failures are its messages and exit 1, and any other
  fatal error (the `signalfd`, listening, `DropPrivileges`) prints the
  helper's `<what failed>: <strerror>` line and exits 1. A failed
  take-back is a `TakeBackFailure` that `server` prints, and the helper
  carries on.
- **Init:** negative errnos, as now; R34 and R35 through `console_say`.

## Dependencies

- **Our libudev, libinput, xkbcommon, FreeType, HarfBuzz, libc++:** as
  gui-toolchain vendors them; FreeType and HarfBuzz also built natively for
  the gate (R56).
- **kdl-org/kdl 2.0.0's test cases:** conformance test data (R55),
  vendored, never built.
- **libFuzzer, ASan, UBSan:** Clang 18's runtime in the image (Q2).
- **Guides:** none beyond the brief's.

## Testing

- **Gate (native, under ASan and UBSan, and again for coverage):**
  - `kdl-core`: `test_utf8`, `test_lexer`, `test_parser` (unit cases, then
    every file of the vendored `tests/test_cases`, R55).
  - `display-core`: one test per module: theme (every row of the problem
    table and the error order), settings, scene layout and states (R21 to
    R24) against a fake `TextShaper`, text field, pointer, geometry (the
    16-rectangle bound under a long burst of motion, `Area()` with
    overlaps), damage (R27), session (R16's coalescing, R29's no frame, a
    burst's bounding rectangle over half the screen counted full, the
    cursor's hotspot on a whole pixel), frame stats (a failed
    write retried 1 second later), output (R10's and R11's choice), frame
    pump (R29's and R30's order).
  - `display-shared`: `test_devices` (with `ScreenNumber` and
    `OrderScreens`); every rejection of the seat messages is `test_codecs`'s.
  - `display-render`: `test_cpu_renderer` runs [Reference
    cases](spec.md#reference-cases) against the decoded references, with
    the vendored Inter and the shipped theme (R41, R28), checks
    `scene-boxes.txt` against the layout at 1280 × 800, and checks that a
    cursor drawn from its cached masks at a new offset matches one drawn
    afresh and builds no mask, and that a command whose bounds miss the
    clip is not dispatched (both through `Counts()`).
  - `display-text`: `test_fonts` (R19: weights, glyph 0, clipping, sizes).
  - `display-sys`: `test_seat_client` (a scripted helper over a socket
    pair: retries, errno replies, close-on-exec, lost helper),
    `test_files`.
  - `seat-core`: `test_policy`, `test_connection` (R4's order, R5, R7 with
    a fake `DeviceOps`, a failed take-back reported).
  - `seat-sys`: `test_server` over real sockets in
    `TESTDIR` with the test's own uid as `display` (R3, R6, R7),
    `test_lookup` over fake trees, `test_runtime_folder` (R2 with the
    test's ids), `test_stop`.
  - Init: `core/test_services`, `core/test_supervisor`'s hold cases, and
    `steps/test_services` and `steps/test_console_shells` against fakes (R32
    to R37, R59's call and its failure line, R46).
  - Python: `tools/imagecmp/tests/` with pytest, coverage and mutmut, and its
    imports test.
  - Bats: `check_lines.bats` (each new rule), `check_seat_imports.bats`,
    `qmp_session.bats`, `smoke_test.bats` (display steps passing, failing,
    updating), `qemu_boot.bats` (R39's options), `make_noop_build.bats`,
    `manifests.bats`.
- **Audit:** `edition_image.bats` (R47, R8's links), `component_rebuilds.bats`
  (R48, R56), `seat imports`, `fuzz` (Q2), Mull, `c++ edges`, the smoke
  test.
- **Left out of the floor (Q1):** in `<D>/display-core/`, `sys/drm.cc`,
  `devices/`, `display.cc` and `main.cc`; in `<D>/seat-helper/`,
  `main.cc`, `sys/device_ops.cc` and `sys/privileges.cc` (dropping the
  bounding set needs root). The smoke steps prove them.
- **To prove in the spike:**
  - DRM: dumb buffers, atomic commits with `FB_DAMAGE_CLIPS` and flip
    events on virtio-gpu under OVMF; whether simpledrm or efifb holds
    `card0`; fbcon drawing nothing while the core is master; the
    helper's `DROP_MASTER` and the core keeping master
    through the passed descriptor; `EVIOCREVOKE` on a passed descriptor.
  - QEMU: PPM screendumps; `input-send-event` to a chosen keyboard (with
    `device` `gpu0`, the keyboard bound to it by `display=`; with none, the
    PS/2 keyboard) and the tablet; the tablet's coordinate mapping; the
    host pointer hidden over the window (R40, proved by a host screenshot).
  - R38's options; Q3's numbers; Q5 with the display steps.
  - libFuzzer linking against the native libc++; the native Meson builds of
    FreeType and HarfBuzz with `libcxx-native`. (Proved: the native Meson
    builds pass `-Dlibdir=lib`, or the install lands in `lib/<triplet>`.)
  - Q4's line count for the helper as designed.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Init (`steps/services.c`) |
| R2 | Shared seat facts (`runtime_layout`), Seat helper (`runtime_folder`, `messages`) |
| R3 | Seat helper (`server`, `listener`) |
| R4 | Shared seat facts (`devices`), Seat helper (`policy`, `connection`, `lookup`, `device_ops`) |
| R5 | Seat helper (`connection`) |
| R6 | Shared seat facts (`protocol`), Seat helper (`listener`, `server`) |
| R7 | Seat helper (`connection`, `device_ops`, `stop`, `server`, `messages`, `main.cc`) |
| R8 | Seat helper (`privileges`, `messages`), Build (`seat-helper` links), Gates and tests (`seat imports`, `edition_image.bats`) |
| R9 | Shared seat facts (`runtime_layout`), Seat helper (`server`), System edges (`seat_client`, `locations`), Composition |
| R10 | Shared seat facts (`devices`), Display core (`output`), Device libraries (`ListScreens`), System edges (`drm`), Composition |
| R11 | Display core (`output`), System edges (`drm`) |
| R12 | Device libraries (`Input`), System edges (`seat_client`) |
| R13 | Init (`steps/services.c`), System edges (`seat_client`) |
| R14 | Display core (`settings`), Device libraries (`Keymap`) |
| R15 | Display core (`pointer`, `session`) |
| R16 | Display core (`scene`, `session`), Composition |
| R17 | KDL parser, Display core (`theme`, `roles`), Text, Composition |
| R18 | Display core (`session`) |
| R19 | Text |
| R20 | System edges (`loop`), Composition |
| R21 | Display core (`scene`, `session`) |
| R22 | Display core (`scene`, `session`) |
| R23 | Display core (`text_field`), Device libraries (`Keymap`) |
| R24 | Display core (`session`) |
| R25 | Display core (`settings`, `geometry`), CPU renderer |
| R26 | Display core (`draw_list`), CPU renderer, Boundary rules |
| R27 | Display core (`geometry`, `damage`), CPU renderer, System edges (`drm`) |
| R28 | CPU renderer, Gates and tests (`display-render`) |
| R29 | Display core (`session`, `frame_stats`, `frame_pump`), System edges (`loop`) |
| R30 | Display core (`frame_pump`), System edges (`drm`), Composition |
| R31 | Display core (`frame_stats`), System edges (`files`) |
| R32 | Init (`steps/console-shells.c`, `core/supervisor.c`) |
| R33 | Init (`core/services.c`) |
| R34 | Init (`steps/services.c`) |
| R35 | Init (`core/services.c`, `steps/services.c`, `sys/pid1.c`, `sys/console.c`) |
| R36 | Init (`core/supervisor.c`) |
| R37 | Init (`core/services.c`, `steps/console-shells.c`) |
| R38 | Kernel and QEMU |
| R39 | Kernel and QEMU, Gates and tests (`qemu_boot.bats`) |
| R40 | Kernel and QEMU, Display bundle files |
| R41 | CPU renderer, Gates and tests (`display-render`) |
| R42 | Build (`update-references`), Smoke test, Image tool, Gates and tests (`display-render`) |
| R43 | Smoke test |
| R44 | Smoke test, Image tool |
| R45 | Smoke test (`qmp-session.sh`) |
| R46 | Gates and tests |
| R47 | Build, Display bundle files, Gates and tests (`edition_image.bats`) |
| R48 | Build, Gates and tests (`make_noop_build.bats`, `component_rebuilds.bats`) |
| R49 | Build, Smoke test |
| R50 | Display bundle files, Gates and tests (`manifests.bats`) |
| R51 | Documents |
| R52 | Documents |
| R53 | Documents |
| R54 | Shared seat facts (`protocol`), Gates and tests (`fuzz`) |
| R55 | KDL parser, Build (`vendor/test-data`), Gates and tests (`kdl-core`, `fuzz`) |
| R56 | Build (`freetype-native`, `harfbuzz-native`, `CXX_LIBS_<kind>`) |
| R57 | Display bundle files, Build (`mkdisk.sh`) |
| R58 | Documents, Build (`MAIN_DIRS`, `DISK_INPUTS`), Smoke test (`smoke-test.sh`) |
| R59 | Kernel and QEMU, Init (`steps/console-shells.c`, `sys/pid1.c`), Smoke test, Documents |
| Q1 | Gates and tests (gcovr, Mull, sanitizers) |
| Q2 | Gates and tests (`fuzz`, corpora) |
| Q3 | Smoke test, Composition, CPU renderer, Display core (`geometry`, `scene`, `session`) |
| Q4 | Seat helper, Shared seat facts, Gates and tests (`seat helper size`) |
| Q5 | Smoke test (one comparison container) |
| Q6 | Gates and tests (`# No guide`, linters) |

## Boundary rules

Each is checked in `scripts/check` unless it says otherwise. The earlier
rules stand. `<C>` is `<D>/display-core` and `<S>` is `<D>/seat-helper`.

- **Pure layers include only standard headers and their own:**
  `cxx-core-include`, whose allowed list gains `<kdl.h>`, over `<C>/core/`,
  `<D>/shared/` and `src/internal/org.solibre.kdl/` (so they make no system call
  and include no library). New rule `seat-core-include` over `<S>/core/`:
  the same, but also allowing a quoted `"shared/<file>.h"`.
- **The renderer sees only the core:** new rule `render-pure-include` over
  `<C>/render/`: an angle include that isn't a bare standard name, or a
  quoted include with a folder other than `core/`. (Pure layers name their
  own headers with no folder.)
- **Layers include no layer beside or above them** (new rules, each a
  quoted include naming that folder):
  - `render-layer-include` (`render/`) over `<C>/core/`, `text/`, `sys/`
    and `devices/`;
  - `text-include` (`text/`) over `<C>/core/`, `render/`, `sys/` and
    `devices/`;
  - `devices-include` (`devices/`) over `<C>/core/`, `render/`, `text/`
    and `sys/`;
  - the existing `sys-include` over `<C>/core/`, `render/`, `text/`,
    `<S>/core/` and `<D>/shared/`.
- **Each program stays in its folder:** new rule `seat-escape` over
  `<S>/`: a quoted include with a folder other than `core/`, `sys/` or
  `shared/`. New rule `display-escape` over `<C>/`: a quoted include with
  a folder other than `core/`, `render/`, `text/`, `sys/`, `devices/` or
  `shared/`.
- **System and library headers only in edges:** `cxx-system-include` over
  `<C>/display.cc`, `<C>/main.cc` and `<S>/main.cc`, besides gui-check's
  and libudev's files.
- **Only `pid1.c` signals:** `pid1-only`, unchanged; the steps reach
  `kill` only through `pid1_signal`, which `_step-imports` enforces with
  `STEP_LIBC_FNS` unchanged.
- **The helper imports only what its job needs** (R8, audit):
  `scripts/check-seat-imports.sh <nm> <seat-helper>` allows the libc
  functions its edges call and libc++'s symbols, and nothing that starts,
  signals or traces a process (`fork`, `clone`, `exec*`, `posix_spawn`,
  `kill`, `ptrace` and the like are absent from the allowlist).
- **The helper links only libc and libc++** (R8, audit):
  `edition_image.bats`, from `readelf -d`'s `NEEDED`.
- **The helper stays small** (Q4): `seat helper size`.
- **No path literal:** the opengrep rule that no string literal under
  `src/*/org.solibre.*/` begins with `/` covers the new C++.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-11-12 | Kernel and QEMU, Smoke test | `--screen` names the virtio-gpu `gpu0`; the `qmp-session.sh` device id is the graphics device's. | `input-send-event`'s `device` names a graphics device, not a keyboard; see the spec's change log. |
| 2026-11-12 | Gates and tests (`fuzz`) | The harnesses compile with `-fsanitize=fuzzer-no-link,address,undefined` and link the fuzzer archive and `libstdc++.so.6` explicitly. | The archive is built against libstdc++; `-fsanitize=fuzzer` against libc++ fails with undefined `std::__cxx11` symbols. |
| 2026-11-12 | Display core (`devices/keymap`) | The keymap sets xkbcommon's log level to critical, so a failed compile prints the core's one message. | The kernel log's `/dev/kmsg` writer is rate limited (10 lines in 5 seconds), and xkbcommon's several error lines dropped the core's own message. |
| 2026-11-13 | System edges (`seat_client`, `drm`), Composition, State | `SeatClient::Open` gives a move-only `SeatDevice` given back with `Close(SeatDevice)`; `OpenRestricted`/`CloseRestricted` serve libinput alone; `Screen::Read` borrows the descriptor and the composition keeps the chosen `SeatDevice`. | spike-1 architecture-reviewer 1, bug-reviewer 6, resource-leak-reviewer 3: a failed `Screen::Read` closed a descriptor twice. |
| 2026-11-13 | System edges (`drm`), Display core (`frame_pump`), Flows | `Start` checks the mode blob and shows a cleared buffer 0 with a blocking modeset commit; the first frame goes into buffer 1. | spike-1 architecture-reviewer 2, spec-reviewer 9, bug-reviewer 3: a modeset failure printed `cannot show a frame`, not R11's message. |
| 2026-11-13 | Display core (`roles`, `theme`), Text | Roles are one enum per kind with their names; `ResolvedTheme` holds arrays indexed by them; `FontToken` has its name; `Fonts::Load` takes the two font tokens and the scale. | spike-1 architecture-reviewer 3: role names were written in three places and looked up by string. |
| 2026-11-13 | Shared seat facts (`devices`), Seat helper (`policy`, `connection`, `device_ops`), State | `IsAllowedDevice` gives a `DeviceKind`, passed to `DeviceOps::Open`; `DeviceTable` keeps `{UniqueFd, DeviceKind}` and `Connection` only handles. | spike-1 architecture-reviewer 4: device facts kept twice, classified in an untested edge. |
| 2026-11-13 | System edges (`seat_client`), Composition, Seat helper (`server`), Flows | `SeatClient::OnReadable()` sets and returns the lost state; a failed `Present` or input read asks it before choosing a message; on `SIGTERM` the helper shuts the connection down before taking devices back. | spike-1 architecture-reviewer 5 (hang-up handling in the composition), bug-reviewer 8 (`Permission denied` printed instead of `lost the seat helper`). |
| 2026-11-13 | Shared seat facts (`devices`), Device libraries | `ScreenNumber` and `OrderScreens` in `shared/devices.h`; `ListScreens` only gathers. | spike-1 architecture-reviewer 6: R10's order sat in an untested edge. |
| 2026-11-13 | Image tool, Smoke test, Build, Testing | `compare` gains `--only` beside `--region`; the smoke boxes come from `scene-boxes.txt`, written by `update-references` and checked by `test_cpu_renderer`. | spike-1 architecture-reviewer 7 and 8, spec-reviewer 10 and 28, bug-reviewer 4 and 14. |
| 2026-11-13 | Display core (`frame_stats`), Composition, Testing | `FrameStats` counts samples by tenths of a millisecond in a map, and `Attempted` makes a failed write retry 1 second later. | spike-1 resource-leak-reviewer 1 (samples grew with uptime), spec-reviewer 11 and bug-reviewer 1 (a failed write spun at 1 kHz). |
| 2026-11-13 | Display core (`geometry`), Testing | `Region` holds at most 16 rectangles, which may overlap, as the spec's Damage bounds them, with `Covers`. | spike-1 performance-reviewer 2 and 6, resource-leak-reviewer 2. |
| 2026-11-13 | System edges (`loop`), Flows | `main.cc` blocks `SIGTERM` first. | spike-1 spec-reviewer 12, bug-reviewer 7: a `SIGTERM` during start killed the core by signal. |
| 2026-11-13 | Seat helper (`privileges`, `messages`, `main.cc`), Gates and tests, Errors | `DropPrivileges` after the runtime folder; the seat imports allow `prctl` and `capset`; the helper's fatal-error line. | spike-1 security-reviewer 3 and spec-reviewer 13 (spec R8 and Messages). |
| 2026-11-13 | Testing (To prove in the spike) | The keyboard item names the `gpu0` route. | spike-1 spec-reviewer 26. |
| 2026-11-13 | CPU renderer, Smoke test, Traceability | Integer blending and solid row fills; a second smoke boot at 2560x1600 runs `frame time at scale 2`. | The user's answer to spike-1 performance-reviewer 1: Q3 holds at both scales, with separate limits. |
| 2026-11-13 | Kernel and QEMU | The window mode adds the display option that hides the host pointer. | The user's answer to spike-1 spec-reviewer 14 (spec R40). |
| 2026-11-13 | Seat helper (`device_ops`, `listener`, `main.cc`) | The helper never calls `SET_MASTER`; the socket is bound (chown, chmod) before `DropPrivileges` and listens after it. | The fix round: `DROP_MASTER` passes `drm_master_check_perm` without `CAP_SYS_ADMIN` for a file that was master, `SET_MASTER` could not pass it otherwise, and `chown` needs `CAP_CHOWN`. |
| 2026-11-13 | Kernel and QEMU | The window's option is `-display cocoa,show-cursor=off`, proved. | The fix round's host screenshot. |
| 2026-11-13 | CPU renderer, Display core (`draw_list`, `scene`), Testing, Traceability | "What keeps it inside Q3": `Render` skips commands whose `Bounds()` miss each rectangle; the cursor's polygons are cached as masks, reused at whole-pixel offsets, with `DrawCursor` putting the hotspot on a whole pixel; mask runs of 255 are solid rows; floating point only for edge coverage and mask building. | spike-2 performance-reviewer 1 (the cursor was sampled per pixel), 2 (every command drawn per rectangle), 3 (the "no floating point per pixel" claim). |
| 2026-11-13 | Display core (`scene`) | `Layout` takes a `ScreenGeometry` (pixels and scale) rather than a logical size; `SceneState` holds the button's state, and `Session` keeps whether a press began over the button. | The rebuild: the layout needs the scale for its device-pixel boxes, and the press is input state, not what the drawing depends on. |
| 2026-11-13 | Display core (`geometry`, `session`), Testing | `Region::Area()`; `Frame::full` is damage over half the screen. | spike-2 performance-reviewer 2, with the spec's Definitions. |
| 2026-11-13 | Display core (`damage`) | `DamageTracker` is made from the buffer count and the screen's rectangle, which every buffer and the kernel start with. | The rebuild: the whole screen at first needs the screen's size. |
| 2026-11-13 | Seat helper (`connection`, `device_ops`, `server`, `messages`), Flows, Errors, Testing | `TakeBack` checks `EVIOCREVOKE` and `DROP_MASTER` and reports a failure, which `server` prints; `DROP_MASTER`'s reliance on the helper being the opener is noted. | spike-2 security-reviewer 2, with the spec's Messages. |
| 2026-11-13 | Init (`sys/pid1.c`, `steps/console-shells.c`), Kernel and QEMU, Flows, Testing, Traceability | `pid1_disable_cad()` before the display starts; the SysRq option, written in hex. | spike-2 security-reviewer 3, the user's decision (spec R59). |
| 2026-11-13 | Device libraries (`Input`), Composition, Flows | `Input::Read` gives libinput's errno; the composition checks `Lost()` after each read and calls `OnReadable()` only on a failure. | spike-2 architecture-reviewer 3: `Read` couldn't report the failure the flow relied on, so the spike asked the socket after every batch. |
| 2026-11-13 | Flows | The helper start flow is `Bind`, `DropPrivileges`, `Listen`. | spike-2 architecture-reviewer 1. |
| 2026-11-13 | Smoke test, Documents | Each smoke boot gets its own fresh image copy; filesystem-hierarchy's R36 and `make smoke-test` row and console-shell's Ctrl-Alt-Del line are edited; `keyboard hotplug` waits 1 second after Shift and after `y`, noted as depending on a delay. | spike-2 spec-reviewer 1, security-reviewer 3, bug-reviewer 1. |
| 2026-11-13 | Change log | The `## Change log` heading is restored. | spike-2 spec-reviewer 6, architecture-reviewer 2, bug-reviewer 2. |
| 2026-11-13 | Smoke test, Documents | The second UEFI boot gets the whole-log check and the direct boot runs last; filesystem-hierarchy's direct-boot assumption is edited. | spec-4 spec-reviewer 1 (spec R43, R58). |
| 2026-11-13 | CPU renderer, Testing | `CpuRenderer::Counts()` (commands dispatched, masks built); `test_cpu_renderer` checks a cached cursor builds no mask and a missed command isn't dispatched. | design-3 architecture-reviewer 1: the fast paths don't change the output, so no unit test or Mull saw them. |
| 2026-11-13 | CPU renderer | A dispatched command loops only over its bounds, clip and rectangle; a corner row samples only the curve's pixels and fills the span between as a solid row. | design-3 architecture-reviewer 2. |
| 2026-11-13 | CPU renderer | A polygon's fill takes scanline coverage, and its stroke takes the distance of each pixel's centre from the outline, with round joins. | The rebuild: the design said scanline coverage for polygons, but the stroke measures distance, as the renderer and its tests do; this differs from the spike's design on purpose. |
| 2026-11-13 | Composition | The frame time runs from before `BuildFrame` to `Present`'s return. | design-3 architecture-reviewer 3: the span Q3's limits came from. |
| 2026-11-13 | State | `CpuRenderer` owns the polygon masks and lives as long as the loop; `DeviceTable` keeps each descriptor's path. | design-3 architecture-reviewer 4. |
| 2026-11-13 | Shared seat facts, Seat helper, System edges | `UniqueFd` is one header in `shared/`, which includes `<unistd.h>`; the gate's pure-core include rule leaves that file out. | rebuild-1 cleanliness-reviewer 4, jscpd: three copies of one rule. |
| 2026-11-13 | Device libraries, Composition, Errors | `Compile`'s log level and `Key`'s text size are in the text again; `devices/` gives string descriptions; the fonts load before the core connects; `RunDisplay` is split into stages. | rebuild-1 spec-reviewer 4 and 9, architecture-reviewer 1, cleanliness-reviewer 1. |
| 2026-11-14 | Seat helper (`policy`, `device_ops`), Decisions | `ResolveDevicePath` reads nothing that is neither in the devices folder nor above it; `DeviceTable` opens with `openat2` beneath the folder. | rebuild-2 bug-reviewer 1: the component check passed `/virtual/devices/../../root/x/...`. |
| 2026-11-14 | System edges (listener) | The listener's `sendmsg` flags include `MSG_DONTWAIT`, so a reply that can't be sent at once ends the connection (R3). | rebuild-2 spec-reviewer 3. |
| 2026-11-14 | Shared seat facts, Decisions | `shared/interface.h` is listed, with why the core's ports keep their own copy of its rule; `seat_client`'s entry names `Waits`; the check-before-open decision names `openat2`, not `O_NOFOLLOW`. | rebuild-4 architecture-reviewer 2, spec-reviewer 2. |
| 2026-11-15 | Shared seat facts, Boundary types, Gates and tests | `shared/protocol` and `test_protocol` are gone, and the seat messages are decoded by `protocol/seat.h`; the `fuzz` gate builds the generated decoders' harnesses in place of `fuzz_seat_request`. | scene-workers R60, R8 and Q2. |
| 2026-11-15 | System edges (stop, server, main) | `StopOnSigterm` becomes `WatchSignals`, which also takes `SIGCHLD`, with `TakeSignals`; `Serve` reads its signal descriptor. | scene-workers R12: the helper reaps its children when `SIGCHLD` arrives. |
| 2026-11-15 | Shared seat facts, System edges (listener, loop, clock), Testing | `unique_fd.h`, the core's `clock.h` and `loop.h` and the helper's `listener` move to `src/internal/org.solibre.service-kit/kit/` as `unique_fd.h`, `clock.h`, `event_loop.h` and `seqpacket.h`, in `solibre::kit`; the loop gains `Unwatch` and `SetWritable`, the socket calls `Connect` and a `Receive` with its limit that tells an empty message from a hang-up; `test_loop`, `test_clock` and `test_listener` move with them as the kit's `test_event_loop`, `test_clock` and `test_seqpacket`; the display behaves as before. | config-service: the display's shared edges moved into the service kit. |
| 2026-11-15 | Init | `core/display.c` and `steps/display.c` are replaced by `core/services.c` and `steps/services.c`, which run the display's two processes as two rows of a table, and the config server as another that backs off; the display's cases and tests are kept as they were, and R33 to R37 hold unchanged. | config-service R57: one supervisor for both services. |
| 2026-12-09 | Boundary rules, System edges | `display-config-include` keeps the config library's headers to `display-core/sys/stored_variant.cc` and its test; the core is a client of the config server, and of no other, through `sys/stored_variant.h` | system-settings R2, R27: the core's config client. |
| 2026-12-13 | Approach, Components, KDL parser: `src/internal/org.solibre.kdl/`, Init: `src/commands/org.solibre.init/`, Build: the Makefile, `scripts/mkdisk.sh`, `vendor/`, Gates and tests, Testing, Boundary rules, Change log | Paths moved by source-layout. Renamed by source-layout. | source-layout R14, R36. |
