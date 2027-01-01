# Spec: slider-follow-ups

## Summary

The toolkit's `Slider` gains optional **tick marks**: small lines beside the
slider, as often as the app's developer sets, which the knob can be locked to.
The demo app gains a vertical
slider with steps, a disabled vertical slider, and five sliders with tick
marks. A slider without tick marks doesn't change.

## Scope

**In scope:**

- `Slider`'s tick marks: horizontal and vertical, with and without a step.
- Locking the knob to them, as an option.
- Their theme roles.
- The demo's Slider section, tests, reference pictures and docs.
- One fix in the display service: a box that asks for its size in a window's
  first commit is told it on the window's first layout.

**Out of scope:**

- Text at a tick mark.
- Tick marks on any other widget.
- Changes to the commit gate, handoff gate, audit, breaches, smoke test rows
  and Docker setup. None is needed.

## Definitions

Slider, Tick mark, Linked label and Focus indicator are the glossary's. The
brief calls tick marks "guide lines". "Step" is always `Slider::SetStep`'s.

- **Form:** one of the four ways the app says where the marks come (R29): an
  interval in values, a percentage of the range, a number of marks, or a list
  of values.
- **Interval:** how far apart the tick marks are, in the slider's own values,
  whichever of the first three forms gave it. A list has none.
- **Mark values:** the values the form describes, whether or not their marks
  show. With an interval: the minimum, the minimum plus each whole multiple of
  the interval that is below the maximum, and the maximum; a multiple within a
  millionth of an interval of the maximum is the maximum. With a list: the
  listed values that are within the range, and no others.
- **Locked:** the app has locked the knob to the marks (R31), and there is at
  least one mark value.
- **Allowed values:** while locked, the mark values; otherwise canvas-slider's,
  which the step decides. The nearest one is the higher of two equally close,
  as there, and while locked, the lowest or highest for a number past them.
- **Even interval:** one that divides the range into a whole number of
  intervals, 1 or more, give or take a millionth of an interval.
- **Track length:** the slider's length less the knob's 16 units: 144 units
  for a slider of the `auto` length, 160. Which marks show goes by the length
  as the app hears it, rounded to a whole unit.
- **Closest distance:** the least space allowed between the centers of two
  neighboring tick marks, as R27 sets it.
- **Middle mark:** the mark at half the range. There is one only when the form
  puts it there. With an interval, that is when it is even and gives an even
  number of intervals: every 25 of 0 to 100 has one at 50, and every 30 has
  none. With a list, it is the listed value nearest to half the range, if
  within a millionth of the range of it.
- **End marks:** the minimum's and the maximum's. With a list, each is the
  listed value nearest to that end, if within a millionth of the range of it,
  so a list may have neither.

The look was settled by the user from a prototype on 2027-01-01 (source:
`spike/prototype-slider-tick-look` at 463f16f0), which set R27's choices and
defaults.

## Requirements

### Setting tick marks

- **R1:** A slider has no tick marks until the app turns them on, in one of
  R29's forms. Turned on with no form given, they come every 10 percent of the
  range, as that percentage would give them, replacing any form in use. The app
  can remove them again, whichever form set them. Removing them forgets the
  form, and keeps R27's choices and R31's lock, which can also be set before
  the marks are first on. Acceptance: a locked slider with faint marks every 25
  of 0 to 100, whose marks are removed and then turned on with no form, is
  locked and has faint marks every 10.
- **R29:** The app gives one of these forms. Setting one replaces the form set
  before, and keeps R27's choices and R31's lock.

  | Form | What it takes | The interval it gives |
  | --- | --- | --- |
  | Interval in values | a number above 0 | that number |
  | Percentage of the range | a number above 0; 100 is the whole range | that share of the range |
  | Number of marks | a whole number from 2, both end marks counted | the range divided by one less than that number |
  | List of values | up to 101 different values within the range (R32) | none |

  Acceptance: on 0 to 200, an interval of 50, a percentage of 25, 5 marks and
  the list 0, 50, 100, 150, 200 each give marks at those values.
- **R32:** A list's values may come in any order, and one given twice counts
  once. Only the listed values have a mark: the minimum and maximum have one
  only when listed. An empty list removes the marks, as R1 says. Acceptance: on 0 to 100,
  the list 50, 10, 0, 50, 100 has marks at 0, 10, 50 and 100, and the list 20,
  60 has two marks.
- **R2:** Each form gives `kOutOfRange` for what it doesn't take: an interval
  or a percentage that isn't finite, is 0 or below, or is the smallest double
  above 0, which `SetStep` refuses too; a number of marks below 2; and a list
  with a value that isn't finite or is outside the range, or with more than 101
  different values. Each can also give the errors any widget setter gives. A
  refused call changes nothing, the form in use included.
- **R3:** An interval above the range, or a percentage above 100, is accepted:
  its mark values are the minimum and the maximum. A number of marks above what
  fits is accepted too, and R8 leaves some out.
- **R30:** `SetRange` keeps the form and its number, and is never refused for
  them. An interval in values stays the same, so its marks move along the
  slider. A percentage's or a number's marks stay at the same places along it,
  and mark new values. A list keeps its values, so its marks move too; one that
  the new range leaves out has no mark until a later range holds it again.
  Acceptance: when 0 to 100 becomes 0 to 200, an interval
  of 25 goes from 5 marks to 9, and a percentage of 25, or 5 marks, still shows
  5, now at 0, 50, 100, 150 and 200.
- **R4:** The marks follow each accepted change of R29's forms, R27's choices
  and `SetRange`, before and after the slider is shown, and during a drag,
  which goes on. Setting tick marks never runs `OnChanged`, and changes the
  value only as R33 says.
- **R27:** The app can choose each of these for a slider's marks, and every
  combination is accepted and drawn as R8 to R15 say:

  | Choice | Default | Others |
  | --- | --- | --- |
  | Sides | one side | both sides |
  | Longer marks | the middle and end marks | the middle mark; none |
  | Closest distance | 6 units | 8 units; 12 units; none, which leaves no mark out for being close |
  | Bar | centered in the slider's box | not centered |
  | Color | strong | medium; faint |
  | Size | regular: 6 long, 4 from the knob | compact: 4 long, 2 from it; airy: 8 long, 6 from it |
  | Thickness | 1 unit | 2 units |

- **R28:** An app that turns the marks on and sets no choice gets every
  default. One that sets some choices gets the defaults for the rest. A choice
  can be changed at any time, by R2's rule for refused calls; it changes no
  other choice and never the value.

### Locking the knob to the marks

- **R5:** By default the knob isn't locked: tick marks don't change which
  values are allowed, nor what a key does, and the step alone decides that. The
  interval and the step may differ.
- **R31:** The app can lock the knob to the marks, and unlock it, at any time.
  While locked:
  - The allowed values are all the mark values, those of marks R8 and R9 leave
    out included, so they never depend on the slider's length.
  - The step decides nothing. `SetStep` is accepted or refused as today and
    keeps its step for later, and `SetRange` is still refused when the range is
    smaller than that step.

  With no mark values, such as before the marks are turned on, the lock is kept
  but does nothing: the step decides, as if unlocked.
- **R33:** After each accepted call that changes the allowed values, the value
  moves to the nearest one, and `OnChanged` doesn't run, as after `SetStep`
  today. Such calls are locking and unlocking, turning the marks on or setting
  any form while locked, removing the marks while locked, and `SetRange`. `SetValue` also
  takes the nearest allowed value, and gives `kOutOfRange` only outside the
  range. Acceptance: at 40 of 0 to 100 with a step of 5 and marks every 25,
  locking moves the value to 50, `SetValue(30)` to 25, and unlocking leaves it
  at 25.
- **R34:** While locked, the user's input picks allowed values, and `OnChanged`
  runs once for each change, as today (canvas-slider R13):
  - A press or drag gives the one nearest to its place (canvas-slider R14), so
    the knob jumps from mark to mark, and stays at the lowest or highest while
    the pointer is past it.
  - Left and Down go to the next one below, Right and Up to the next above.
  - Page Down and Page Up go to the one nearest to 10% of the range away, or to
    the next one that way when that is no move.
  - Home goes to the lowest, End to the highest, which with a list may not be
    the minimum and maximum.
  - At the lowest or highest, a key that would go past it changes nothing, and
    still doesn't reach `OnKey`.

  Acceptance: locked to the list 0, 10, 50, 100 and at 10, Right gives 50, Page
  Up gives 50, and Left gives 0.

### Where the marks are

- **R6:** There is a mark at each mark value, but for those R8 and R9 leave
  out. So with an interval both ends have one, also when it doesn't divide the
  range evenly, as the app may choose. Acceptance: 0 to 100 every 25 has marks
  at 0, 25, 50, 75 and 100; 10 to 20 every 5 has marks at 10, 15 and 20; 0 to
  100 every 30 has marks at 0, 30, 60, 90 and 100.
- **R7:** A mark's center along the slider is where the knob's center is at
  that value, to within one device pixel at every display scale, fractional
  ones included. So at scale 1 a mark 1 unit thick is half a pixel off the
  center of the knob, whose width is even. At a fractional scale, two marks of
  one slider may differ in thickness by one device pixel, and none is thinner
  than one.
- **R8:** When neighboring marks would be closer than the closest distance, or
  more than 101 would show, some are left out, whichever marks are longer. With
  an interval, the end marks stay first, then the middle mark:
  - The minimum's mark, each *k*th multiple's and the maximum's stay, *k*
    being the smallest whole number that keeps both limits.
  - For an even interval, *k* also divides the number of intervals, so the
    marks left are evenly spaced. With a middle mark, *k* divides half that
    number, so the middle mark stays.
  - For any other, a multiple's mark that is too close to the maximum's is
    left out.
  - When no such *k* leaves a multiple, only the end marks stay.

  With a list, marks are taken in this order, each staying when it is no closer
  than the closest distance to every mark taken before: the lowest, the
  highest, the middle mark, then the rest from the lowest up.

  Acceptance, for 0 to 100 with the default distance unless it says: at 160
  units long, every 5 (7.2 units apart) shows all 21, and every 2 (2.9 apart)
  shows every 10, or all 51 with no closest distance. At 120 units long, every
  5 (5.2 apart) shows every 10, or every 25 with a distance of 12, as every 20
  would lose the middle mark. At 160 units long, the list 0, 2, 50, 100 (2.9
  apart at the start) shows 0, 50 and 100.
- **R9:** A slider no longer than its knob, or whose track length is under the
  closest distance, shows no marks and keeps the thickness of R12.
- **R10:** When the slider's length changes, the marks that stay move with the
  track in the same frame. Which marks are left out may follow once the app
  has heard the new length; until then those shown before stay. A slider whose
  length the app doesn't know yet may show its first frame without marks.
  They then appear with no other change by the app, in a window it opens and
  leaves alone too. Nothing else in the window moves when they appear.

### How they look

- **R11:** A tick mark is a straight line across the slider's direction, as
  thick and long as R27 sets, starting R27's distance from the line the knob's
  edge runs along. A longer mark starts at the same place and is 4 units longer
  at its far end, in every size. Only marks that are there are made longer: a
  form with no middle or end mark gains none. No mark touches the track or the
  knob, at any value.
- **R12:** On one side, the marks are below a horizontal slider and to the
  right of a vertical one; on both sides, each mark is on each side. The
  slider's `auto` length stays 160. Its `auto` thickness depends only on the
  choices, never on which marks show:

  | Size | Longer marks | Both sides, or bar centered | One side, bar not centered |
  | --- | --- | --- | --- |
  | regular | some | **44**, the default | 34 |
  | regular | none | 36 | 30 |
  | compact | some | 36 | 30 |
  | compact | none | 28 | 26 |
  | airy | some | 52 | 38 |
  | airy | none | 44 | 34 |

  Centered, or with marks on both sides, the track and knob are in the middle
  of the box, so a label beside the slider lines up with the track. Not
  centered, with marks on one side, the knob's center is 12 units from the top
  edge of a horizontal slider, or the left edge of a vertical one, as in a
  slider without marks.
- **R13:** Given a thickness other than its `auto` one, a slider with marks
  keeps every size of R11 and the track's place of R12. In a thinner one the
  marks reach outside its box, as a knob does today in a slider thinner than
  itself.
- **R14:** The marks draw in these new theme roles, and in the disabled one
  while the slider is disabled. Every one must appear in a theme
  (`missing role`), reported last, in this order, each role before its
  `.disabled`. Hover, a press and the value don't change a mark's color.

  | Color | Role | Token | `.disabled` token |
  | --- | --- | --- | --- |
  | strong | `slider.tick` | `ink-soft` | `ink-disabled` |
  | medium | `slider.tick.medium` | `win-line` | `line-disabled` |
  | faint | `slider.tick.faint` | `line` | `line-disabled` |

- **R15:** The focus ring draws as today: a band 2 units wide whose inner edge
  is the knob's edge, so its outer edge is 2 units from the knob. It covers no
  part of a mark, but for the one device pixel below. At the knob's own mark it
  leaves 2 units clear in the regular size and 4 in the airy one, and just
  touches the mark in the compact one, where at a fractional scale rounding may
  make them overlap by one device pixel.

### Input

- **R16:** The whole of the slider's box takes presses, as today: a left press
  on a mark, or on the space round it, moves the knob's center to the pointer
  at once and starts a drag (canvas-slider R14). The value is the nearest
  allowed one to that place, which is the mark's own only when that is allowed
  and nearest. A press on a part of a mark that
  is outside the box (R13) does nothing.
- **R17:** A press on the knob still drags it from the point pressed, wherever
  the knob is in the thicker box. A disabled slider with marks takes no press,
  key or focus.
- **R18:** The app holds the form, its number or list, R27's choices and the
  lock, and decides which marks show and where, and where the knob stops. The
  worker draws what it is sent, and isn't told about intervals, tick marks or
  the lock as such. A test shows that a press and a key on
  a slider with marks each reach the app, and that the worker's frame stays the
  same until the app sends a change.

### A slider without tick marks

- **R19:** A slider that never had tick marks measures, draws and takes input
  exactly as at 0cda2d73, and the app sends the same messages for it. The
  `slider` reference pictures pass without being retaken. Once its marks are
  removed, a slider again measures and draws as one that never had them.

### Demo

- **R20:** The Slider section of the Controls page keeps its four sliders and
  gains seven, each with a linked label. All are 0 to 100, and each vertical
  one is 120 units high. All with tick marks have R27's defaults and aren't
  locked, but for `Tick marks, locked`. That one is locked, and shows that the
  choices combine: both sides, no longer marks, compact, 2 units thick and
  medium. Every mark below shows, upright too, where every 10 is 10.4 units
  apart:

  | Label | Direction | Value | Step | Tick marks |
  | --- | --- | --- | --- | --- |
  | `Tick marks` | horizontal | 45 | none | on, with no form given: every 10 |
  | `Tick marks, step` | horizontal | 50 | 10 | every 10 |
  | `Tick marks, locked` | horizontal | 50 | none | the list 0, 10, 50, 100 |
  | `Vertical step` | vertical | 50 | 25 | none |
  | `Vertical disabled` | vertical, disabled | 40 | none | none |
  | `Vertical marks` | vertical | 40 | none | every 25 |
  | `Vertical marks, step` | vertical | 50 | 10 | every 10 |

- **R21:** `Volume` and its caption stay first in the section, which the smoke
  row `demo slider` relies on. The horizontal sliders come before the vertical
  ones. The vertical ones stand side by side, in as few lines as fit, and no
  slider or label is cut off in a window 360 units wide (toolkit-showcase
  R33).
- **R22:** `demo-boxes.txt` and the reference pictures this changes are
  retaken, each picture checked by eye. Every existing smoke test row passes
  with no change to its script.
- **R35:** With the section's new sliders, the demo's compact sidebar still
  shows every row. For that, a stack sidebar that isn't compact makes no
  strip; it makes it when it turns compact, with the rows, the selection and
  the footer as they are then, and while compact each change of them reaches
  the strip. What the user sees and every public call stay the same.
  Acceptance: in a window 640 by 640, the demo's strip has the search button,
  each page's row and About; a sidebar that isn't compact, given three pages,
  sends no strip button, and turned compact shows all three, that of the page
  shown filled.

### Tests and documents

- **R23:** A new reference case, `slider ticks`, draws at scales 1 and 2,
  light and dark: horizontal and vertical sliders with marks, at the minimum,
  the middle and the maximum; one each focused and disabled; one with marks
  left out; and each choice of R27 that isn't a default on at least one slider,
  each color also disabled; and one with a list. Tests check:
  - R7 at scales 1, 1.25, 1.5 and 2, each thickness in R12's table in both
    directions, R1's and R28's defaults, what R1 forgets and keeps when the
    marks are removed, and that each of R27's 864 combinations is accepted and
    has R12's thickness.
  - Each form of R29, with every refusal of R2 and the range changes of R30,
    and R8 for an even interval, an uneven one and a list.
  - R31, R33 and R34 for an interval and a list: each way of moving the knob,
    each call R33 names, a stop whose mark is left out, and the step's return
    on unlocking. A native test moves the demo's `Tick marks, locked`.
- **R24:** The contrast test of toolkit-polish-2 R12 also checks that each of
  R14's three `.disabled` roles has at least 1.4 : 1 against `win-bg`, in both
  variants.
- **R25:** These documents change:
  - The toolkit's `docs/reference.md` (the `Slider` row) and `docs/how-to.md`
    (the slider's section) describe tick marks, R29's forms, R27's choices and
    defaults, R12's thicknesses, and the lock, with a warning that the knob
    also stops where a mark is left out.
  - The display's `docs/reference.md` lists R14's six roles.
  - The demo's `docs/reference.md` names the new sliders.
  - `docs/README.md` lists this spec, and the glossary gains Tick mark.
- **R26:** Each earlier spec statement this changes gains a
  `Now: slider-follow-ups R<n>` line and a change log row: canvas-slider's out
  of scope list and A2 (R1), its Allowed values and Nearest allowed value
  definitions (R31), R12 (R33), R14 and R16 (R34), R19 (R12, R14) and R27
  (R20); toolkit-demo's Theme additions (R14); toolkit-polish-2's Shape fill
  definition and R12 (R24); and toolkit-showcase's Demo window, Controls (R20).

## Interfaces

New public calls. The design may add to them, not change what they do. The
first value of each enum is R27's default, and the rest follow its table's
order.

```cpp
// slider.h
enum class TickMarkSides : std::uint8_t { kOne, kBoth };
enum class TickMarkLonger : std::uint8_t { kMiddleAndEnds, kMiddle, kNone };
enum class TickMarkDistance : std::uint8_t { k6, k8, k12, kNone };
enum class TickMarkBar : std::uint8_t { kCentered, kNotCentered };
enum class TickMarkColor : std::uint8_t { kStrong, kMedium, kFaint };
enum class TickMarkSize : std::uint8_t { kRegular, kCompact, kAiry };
enum class TickMarkThickness : std::uint8_t { k1, k2 };

// New members of Slider.
// R1: every 10 percent; and none.
std::expected<void, Error> SetTickMarks();
std::expected<void, Error> RemoveTickMarks();
// R29: one for each form.
std::expected<void, Error> SetTickMarkInterval(double interval);
std::expected<void, Error> SetTickMarkPercentage(double percentage);
std::expected<void, Error> SetTickMarkCount(int count);
std::expected<void, Error> SetTickMarkValues(std::vector<double> values);
// R27: one for each choice.
std::expected<void, Error> SetTickMarkSides(TickMarkSides sides);
std::expected<void, Error> SetTickMarkLonger(TickMarkLonger longer);
std::expected<void, Error> SetTickMarkDistance(TickMarkDistance distance);
std::expected<void, Error> SetTickMarkBar(TickMarkBar bar);
std::expected<void, Error> SetTickMarkColor(TickMarkColor color);
std::expected<void, Error> SetTickMarkSize(TickMarkSize size);
std::expected<void, Error> SetTickMarkThickness(TickMarkThickness thickness);
// R31: off by default.
std::expected<void, Error> SetLocksToTickMarks(bool locks);
```

**App and worker interfaces:** no change. Both stay at version 13, with no new
message, message number or field. The marks are `box` nodes with properties
that `set-box` has today, and the app can hear a slider's length through the
existing `report-size` and `box-sized`. So nothing here clashes with
`vibe/controls-state-in-app-part-1`. The one change to what the worker does:
it sends `box-sized` for a box that asks in a window's first commit on that
window's first layout, as toolkit-showcase's design says, where it waited
for a second commit.

## Quality requirements

Numbered from Q21, as Q1 to Q13 were questions the user has answered.

- **Q21:** An app built against 0cda2d73's toolkit runs unchanged against the
  new one: no exported name is removed, and no public class changes layout.
- **Q22:** canvas-slider's Q1, a p95 of at most 16.7 ms from a drag to its
  frame, still holds in the audit's `slider speed` check, which doesn't
  change. No speed test is added.

## Constraints

- ADR 0039: values and decisions live in the app, and the worker only draws.
- ADR 0032: the marks are composed from existing node kinds and generic
  properties. The existing rules `worker-no-slider`, `slider-value-home` and
  `node-kinds` pass unchanged.
- C++23, no exceptions or RTTI, `std::expected`, as the toolkit is today.
- Each commit passes the light gate, each batch the handoff gate, and the
  audit runs once at the finish. Anything found to need a change to a gate,
  the audit, a breach or a smoke test row is asked first.
- At the finish, the Slider row of the "Solibre UI Widget Toolkit" page is
  updated, and the user is given the command that merges the branch into
  master.
- American spelling.

## Assumptions

The user answered these on 2027-01-01, besides the look:

- **Decided (R29, R30, R32):** the app's developer picks the form, a list of
  exact values included. Not chosen: an interval in values alone.
- **Decided (R1):** marks turned on with no form come every 10 percent.
- **Decided (R5, R31):** the app's developer decides whether the knob moves
  freely or locks to the marks. Not chosen: marks that never lock it.
- **Decided (out of scope):** no text at the marks for now.
- **Decided (the name):** "tick marks". Not chosen: "guide lines".
- **Decided (R6):** with an interval, the maximum always has a mark. Not
  chosen: marks at the interval's multiples alone.
- **Decided (R16):** a click on a mark, or on the space round it, moves the
  knob there. Not chosen: clicks on the track and knob's own 24 units only.

The rest fill in details:

- **A1:** An interval above the range is accepted (R3), although `SetStep`
  refuses such a step: a look shouldn't make `SetRange` fail. Not chosen:
  `kOutOfRange`.
- **A2:** At most 101 marks show (R8), one for each percent, so that a tiny
  interval can't use up a window's 4,096 nodes (`scene/limits.h`). This holds
  with no closest distance too.
- **A3:** The marks don't take the accent color up to the value, and have no
  hover or pressed look, as the unfilled track has none.
- **A4:** New roles rather than `slider.track` and `slider.knob.border`, so a
  theme can set the marks apart.
- **A5:** `Tick marks` and `Vertical marks` in the demo are at values
  between two marks, to show that a slider that isn't locked doesn't stop on
  them.
- **A6:** The demo shows the lock, a list and R27's choices together on one
  more slider, which makes the section one line taller; the reference case
  shows every choice. Not chosen: selects that change a slider's marks live,
  which take several more lines.
- **A7:** Longer marks never add a mark where the form puts none (R11), as
  the prototype showed for every 30. Not chosen: a middle mark of its own, or
  lengthening the marks nearest the middle.
- **A8:** The middle mark is kept whichever marks are longer (R8), so changing
  that choice never moves a mark. The prototype didn't keep it: with a distance
  of 12, its vertical slider showed every 20, where R8 gives every 25.
- **A9:** The prototype's "2 thick" is a choice apart from the size (R27), so
  it combines with compact and airy too.
- **A10:** The marks can't go on the other side alone (above, or to the left),
  which the prototype didn't show.
- **A11:** A locked knob also stops where a mark was left out for space (R31),
  so the values a user can pick don't change with the window's size. Not
  chosen: stopping only on the marks that show.
- **A12:** While locked, the marks replace the step (R31), which comes back on
  unlocking. Not chosen: stops that fit both, which may be none.
- **A13:** A list marks only what it holds, with no mark added at the ends
  (R32), so a knob locked to it can't reach an end that isn't listed.
- **A14:** A listed value outside the range is refused (R2), as `SetValue`
  refuses one, so a mistake shows. `SetRange` isn't refused for one (R30).
- **A15:** A locked slider's arrow keys go to the next mark (R34) rather than a
  fixed amount, as the marks may be unevenly spaced.
- **A16:** An even interval's marks stay evenly spaced when some are left out
  (R8), so an interval that gives a prime number of intervals, or twice one,
  can lose nearly all: every 1 of 0 to 23, at 120 units long, shows only 0 and
  23, and every 1 of 0 to 26, at 160 units long, only 0, 13 and 26. The app can
  pick a wider interval or a smaller closest distance. Not chosen: every second
  mark with an uneven gap at the end, which could also lose the middle mark.
- **A17:** Turning marks on with no form always gives every 10 percent, and
  removing them keeps the look and the lock (R1), so the call means the same
  whatever came before. Not chosen: bringing back the form last used.
- **A18:** Each of R27's choices has a call of its own (Interfaces), as
  `SetStep` is, so a later choice changes no struct's layout (Q21). Not chosen:
  one struct of every choice.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2027-01-01 | Track length (R8, R9) | Which marks show goes by the slider's length rounded to a whole unit | `box-sized`, the only way the app hears it with no new message, carries whole units |
| 2027-01-01 | R15 | In the compact size the focus ring may overlap a mark by one device pixel at a fractional scale | The worker rounds the knob and the mark to pixels apart, and draws every ring above the nodes; changing that would change today's ring |
| 2027-01-01 | R15 | "It covers no part of a mark" names its one exception; the meaning is unchanged | spec-3's spec-reviewer 1: the two sentences read as a contradiction |
| 2027-01-01 | R35 (new) | A stack sidebar makes its compact strip only while it is compact | With R20's new sliders the demo's first turn wanted 4,147 changes, over the limit of 4,096: the toolkit stopped at 4,093 and the compact strip lost every row after `Controls`, with no error. After, the turn counts 3,737 |
| 2027-01-01 | R20, A5 | The two upright sliders with tick marks are labeled `Vertical marks` and `Vertical marks, step` | The longer labels didn't fit two abreast in the 312 units of content at the least window width (R21) |
| 2027-01-01 | Interfaces | `SetTickMarkValues` takes its list by value | It keeps the list it is given, so it takes it to move from; calls are written and behave the same |
| 2027-01-01 | R10, Scope, Interfaces | The marks appear in a window that commits nothing after it opens, for which the worker sends `box-sized` on a window's first layout | The worker noted the asking boxes only on a later commit, so such a window showed no marks, for good. Approved by the user |
| 2027-01-01 | Interfaces | The rule for a box's first report is cited from toolkit-showcase's design, not its R21 | R21 is about the sidebar's mode; the design states the rule |
