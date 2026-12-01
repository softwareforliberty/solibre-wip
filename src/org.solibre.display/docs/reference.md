# Reference

## Theme file

KDL v2; names match `[a-z][a-z0-9]*([.-][a-z0-9]+)*`; lengths are in logical
units.

| Node | Rules |
| --- | --- |
| `variant "<name>" { color "<token>" "<colour>" ... }` | exactly one each for `light` and `dark`, defining the same colour tokens; `#rrggbb` or `#rrggbbaa` |
| `radius "<token>" <n>`, `spacing "<token>" <n>` | `n` 0 to 1000 |
| `font "<token>" bundle="<id>" file="<name>" size=<n> weight=<w>` | `n` 1 to 512; `w` 1 to 1000 |
| `fallback bundle="<id>" file="<name>"` | at most 7 |
| `duration "<token>" <ms>` | `ms` 0 to 10000 |
| `role "<role>" "<token>"` | every role the scene uses appears |

An error prints `display-core: <file>: <where>: <problem>`; the problems are
`malformed node`, `invalid name`, `invalid colour`, `out of range`,
`duplicate`, `missing variant`, `missing in <variant>`, `unknown token <token>`
and `missing role`. Only the first is reported.

## Roles

| Group | Roles |
| --- | --- |
| Desktop and card | `desktop.background`, `card.fill`, `card.border`, `card.radius`, `card.padding`, `card.gap` |
| Text and fonts | `text.title`, `text.secondary`, `text.body`, `font.title`, `font.body`, `font.window.title` |
| Fields | `field.fill`, `field.border`, `field.border.focus`, `field.fill.disabled`, `field.caret`, `field.selection`, `field.placeholder`, `field.radius` |
| Buttons | `button.fill`, `button.fill.hover`, `button.fill.pressed`, `button.fill.disabled`, `button.text`, `button.text.disabled`, `button.radius` |
| Windows | `window.background`, `window.title.fill`, `window.title.fill.inactive`, `window.title.fill.unresponsive`, `window.title.text`, `window.close.fill`, `window.close.fill.hover`, `window.border`, `window.unresponsive.overlay` |
| Scrolling and lists | `scroll.indicator`, `scroll.bar.track`, `scroll.bar.thumb`, `scroll.bar.thumb.hover`, `scroll.bar.thumb.pressed`, `scroll.bar.width`, `list.row.fill`, `list.row.placeholder` |
| Other | `focus.ring`, `cursor.fill`, `cursor.border`, `progress.track`, `progress.bar` |

## Startup file

`/library/settings/machine/org.solibre.display/startup.kdl`, KDL v2, read once.
Nodes: `desktop` (at most once), `app "<app id>"` (at most once for each id) and
`test-client "<title>"`; at most 8 in all. The shipped file holds only `desktop`.

## Settings

`display.kdl`: `display scale=<1 to 4>`. `keyboard.kdl`: `keyboard` with
strings `rules`, `model`, `layout`, `variant`, `options`.

## The `app` interface

Messages, by direction. From the worker: `session`, `region`, `key`, `focus`,
`close`, `edited`, `submitted`, `rows-wanted`, `resized`, `ping`. From the app:
`join`, `create-window`, `destroy-window`, `node-add`, `node-remove`, `set-box`,
`set-text`, `set-surface`, `set-region`, `set-button`, `set-scroll`, `set-list`,
`set-field`, `set-transition`, `animate`, `stop-animation`, `commit`, `pong`.
Version 3 adds, from the worker, `environment`, `hovered`, `picked`, `settings`,
`quit` and `reopen`; from the app, `set-menu`, `remove-menu`, `set-app` and
`set-title`; and the desktop's own, which only its connection sends or gets:
`found-app`, `app-state`, `focused-app`, `focused-menu`, `focused-menus-end`,
`dismiss`, `activate`, `quit-app`, `open-settings`, `pick` and `raise-window`.
`create-window` gains a `kind` (`normal`, `bar`, `dock` or `menu`), and
`set-surface` an `alpha` mode. `region` gains a `count`: 0 for `pressed` and
`released`, and for `clicked` the number of clicks in a row on the same node,
each press within 500 ms of the last (1 to 255, from the input events' own
times, which the `worker` interface's `pointer` now carries as `time`). The schema is
`src/org.solibre.display/protocol/app.kdl`.

The core also keeps `core/apps` beside `core/windows`: one line for each running
app, `<app id> <pid> <state> <focused> <windows>`.

| Limit | Value |
| --- | --- |
| Windows of one app connection | 256 |
| A window's width and height | 64 to 4096 units |
| Nodes per window | 4096; depth 32 |
| Pending changes before `commit` | 4096 |
| Transitions and animations per window | 256 |
| Text in one window's tree | 256 KiB |
