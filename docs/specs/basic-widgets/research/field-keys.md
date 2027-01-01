# How can code inside the toolkit hear Up and Down in a focused TextField, and what do its keys and focus loss do today?

Checked: 2026-12-31, against this repository at commit d5d433e9, by reading
code and tests. No test was run.

Paths: `tk/` is `src/libraries/org.solibre.toolkit/`, `dw/` is
`src/services/org.solibre.display/display-worker/core/`, and `dwt/` is
`src/services/org.solibre.display/tests/display-worker/core/`.

## Answer

Set a focus key taker (`WidgetNode::SetFocusKeyTaker`) on the widget's box,
or on the field's own node. Plain Up and Down in a focused field are used by
neither the worker nor the field, so the taker gets them, and taking one keeps
it from `Window::OnKey`. No protocol, worker or core change is needed.

Enter never runs twice. The field takes Return and keypad Enter, runs
`OnSubmitted`, and `Window::OnKey` doesn't run. So a field in a dialog must
pass its `OnSubmitted` to the dialog's default answer itself: today Enter in
such a field would not press the default button.

A click on any `Button`, Tab stop or not, leaves the focus in the field, so
**the number field can't rely on focus loss to check typed text before a button
steps**. `Parts::SetFocusStop(box, &field)` takes the box's buttons out of the
Tab order.

## What each key does in a focused field

"Goes on" means: the focus key takers from the field's node upward, then
window key takers (a list with its keys on, a search field), then Escape
closing a panel window, then `Window::OnKey` [1].

| Key | Today |
|---|---|
| Up, Down | The field does nothing; the key goes on. |
| Super+Up, Super+Down | The field takes it: caret to the start or end of the text. A taker can't hear it. |
| Page Up, Page Down | The field does nothing; the key goes on. A list with its keys on in the same window takes it. |
| Enter, keypad Enter | The field takes it, with any modifier and on each repeat, and runs `OnSubmitted` if one is set. It goes no further, even with no handler set. |
| Escape | The field does nothing; the key goes on. |
| Tab, Shift+Tab | The worker takes it and moves the focus. The app never gets the key. With no other Tab stop, the focus stays and no loss is told. |

## What each focus loss does

`OnFocusChanged(false)` is the only signal the field gives.

| Cause | Today |
|---|---|
| Click on another field or text area, or a linked label whose control takes focus | The field loses the focus; `OnFocusChanged(false)` runs. |
| Click on a button, switch, choice, region or empty space | The focus stays; nothing runs. |
| Tab or Shift+Tab to another stop | `OnFocusChanged(false)` runs. |
| The window loses keyboard focus | The field stays the focused control; `OnFocusChanged` doesn't run and `HasFocus()` stays true. Only `Window::OnFocused(false)` runs. |
| The field is disabled, or its box hidden | `OnFocusChanged(false)` runs. |
| The field is removed | Nothing runs. |

## Findings

**The key path**

- The worker sends the app every key it didn't take, with the focused node.
  [2] Pinned by `TestAKeyNotTakenCarriesTheFocusedControlToTheApp`
  (`dwt/test_worker.cc:779`).
- For a plain field, the worker takes only Tab: its other rules are for a
  grid, a radio option, a button, a switch or a choice. [3] Pinned by
  `TestAFocusedFieldDoesNotTakeTheAreaKeys` (Up, Down, Page Up, Page Down,
  `dwt/test_interaction.cc:2126`) and
  `TestAPlainFieldTakesNoKeyAndMakesNoEdit` (`:1788`).
- The display core takes only its Super shortcuts (letters, digits, comma).
  [4]
- In the app, a key goes to the grid's input, then the text input, then
  `WindowEvents::Key`; whichever takes it ends the path. [5] Pinned by
  `TestAKeyGoesToTheTextInputAndTheWindowHearsItOnlyWhenNotTaken`
  (`tk/tests/core/test_dispatch.cc:966`).
- `WindowNode::Key` then runs the steps of "goes on" above. [1] Pinned by
  `tk/tests/api/test_key_path.cc:118-160`.
- So `Window::OnKey` doesn't run for a press, repeat or release of a key the
  field took. [5][6]

**Up, Down, Page Up, Page Down**

- The field's key table has only Super+Up and Super+Down; plain ones match
  nothing. [7] Pinned by `TestTheAreaKeysAreAnAreasAlone`
  (`tk/tests/core/test_text_keys.cc:92`) and
  `TestSuperUpAndDownGoToTheEndsOfTheText` (`:55`).
- Shift doesn't change the match, so Shift+Up goes on too, as do Alt+Up and
  Control+Up. [7] A taker must check modifiers itself if it wants plain keys
  only.
- A key with no printable text isn't typed. [8]
- A focus key taker also gets releases (`pressed` false) and repeats
  (`repeat` true). It isn't called while its node is disabled. [9]
- `Select` steps this way, checking `pressed` and keysyms 0xff52 and 0xff54.
  [10] Pinned by
  `TestUpAndDownSelectTheNeighboursSkippingSeparatorsAndStopAtTheEnds`
  (`tk/tests/api/test_select.cc:188`).
- `SearchField` uses the older window-wide `SetKeyTaker` and checks
  `HasFocus()` itself. [11] The focus taker suits a number field better: it runs
  only for its own focus, and before a list's keys.
- The grid's cell editor hears Up and Down through a grid-only path in
  `Dispatch` [12], so it isn't a pattern for a plain field.

**Enter**

- `FieldTexts::Key` checks Return and keypad Enter before modifiers, and
  `TextInput::Enter` runs `Submitted` and returns true for any known field,
  handler or not. [6][13] Pinned for Return by
  `TestEnterSubmitsAndAKeyTheFieldDoesNotKnowIsNotTaken`
  (`tk/tests/integration/test_field_texts.cc:160`) and
  `TestAnEditWithNoHandlerIsKeptAndEnterReachesItsHandler`
  (`tk/tests/api/test_text.cc:482`).
- A dialog answers Enter only from `Window::OnKey`. [14] So it hears Enter
  when no field, text area or button has the focus. With a button focused,
  the worker presses that button and takes the key. [3]
- A held Enter repeats `OnSubmitted`. `DialogState::Answer` ignores every
  answer after the first. [14] Pinned for two clicks by
  `TestADialogAnswersOnce` (`tk/tests/api/test_dialogs.cc:267`).

**Escape**

- It reaches a dialog's `Window::OnKey` from a focused field, and answers with
  the cancel button. [1][14] Pinned in parts, none with a field in a dialog:
  `TestKeysThatAreNeitherTextNorFieldKeysGoToTheApp`
  (`dwt/test_interaction.cc:1809`),
  `TestEscapeInANormalWindowIsAKeyLikeAnyOther`
  (`tk/tests/api/test_window_kinds.cc:130`) and
  `TestEscapeAnswersWithTheCancelButtonsNone`
  (`tk/tests/api/test_dialogs.cc:222`).

**Tab and focus**

- Tab moves the focus and is taken whenever the window has a Tab stop. [3]
  Pinned by `TestTabMovesTheFocusInTreeOrderAndWraps`
  (`dwt/test_interaction.cc:1215`) and
  `TestTheOnlyFocusableStaysTheFocusWhenTabbed` (`dwt/test_focus.cc:123`).
- A press moves the focus only when it lands on a field or text area. A grid
  part leaves it to the app, and a linked label moves it on release. [15]
  Pinned by `TestAPressOnAnEnabledFieldFocusesItAndOneOnAButtonDoesNot`
  (`dwt/test_interaction.cc:805`), which also presses other places, and
  `TestAPressOnASwitchLeavesTheFocus` (`:2230`).
- The window's keyboard focus changes no field's focus. [16] Pinned, with
  Tab, a press, disabling and removal, by
  `TestEachCauseOfAFieldsFocusChangeIsTold` (`:1584`); removal also by
  `TestACommitThatDisablesOrRemovesTheFocusedFieldTellsOnlyOfTheFirst`
  (`dwt/test_window_scene.cc:1550`), and hiding by
  `TestAFocusedFieldInAHiddenBoxLosesTheFocusAndTellsTheApp` (`:1727`).
- The app side is pinned by `TestAFieldHearsItLoseTheFocusAndKeepsTheLatest`
  (`tk/tests/api/test_text.cc:551`). `HasFocus()` is already false when the
  handler runs, and the field's undo steps are dropped after it. [17]

**Buttons out of the Tab order**

- `Parts::SetFocusStop(box, &control)` makes one control the box's only Tab
  stop. [18] The worker then skips every other control under the box. [19]
  The protocol already carries it as `focus-stop` [20], and the sidebar list
  uses it. [21] A `Button` has no such setting of its own.
- Pinned by `TestAControlInABoxWithAFocusStopIsFocusableOnlyAsTheStop`
  (`dwt/test_focus.cc:73`), `TestEveryNodeBelowABoxWithAFocusStopNamesTheStop`
  (`dwt/test_frame.cc:299`) and `TestTheListIsOneTabStopOnTheSelectedRow`
  (`tk/tests/api/test_sidebar_list.cc:482`).
- The stop must already be under the box, or the call gives an error. [18]
- `SearchField`'s clear button is a region instead: it takes clicks, never
  the focus [11], and has no hover or pressed look of its own. [22] A
  `Button` keeps those looks.

**What the two widgets need, from the above**

- **Number field:** a taker for Up and Down; the check of typed text on
  `OnSubmitted`, on `OnFocusChanged(false)`, and before every step, by key or
  button; `SetFocusStop` for its buttons. If text must also be checked when
  the window loses keyboard focus, closes, or the field is removed, no field
  signal covers it.
- **InputDialog:** `OnSubmitted` calls the default answer. `Window::OnKey`
  stays for when the field isn't focused. The two can't both run for one
  press.

**vibe/canvas-slider** (at e96289e4, branched from d5d433e9)

- It changes some cited files but none of the behavior above.
- `tk/core/dispatch.cc` adds `BoxTakes` between the grid and the text input;
  it acts only when the focused node is a box marked focusable, so a field's
  keys pass it.
- `widget_node.*` and `events.h` gain box pointer and key hooks, and
  `window_node.h` gains `BoxLeft`. The key takers are unchanged.
- In the worker, `interaction.cc`, `focus.cc` and `frame.cc` add focusable
  boxes and box presses. A press on such a box moves no focus either, so
  clicking a slider won't take the focus from a field.
- `field_texts.cc`, `text_keys.cc`, `text_input.cc`, `field_editor.cc`,
  `parts.h`, `text_field.cc`, `search_field.cc`, `button.cc`, `dialog.cc` and
  `select.cc` are unchanged.
- It does shift line numbers in the changed files, and it changes `app.kdl`
  and `worker.kdl`.

## Sources

All read 2026-12-31 at d5d433e9; the branch was read with `git diff
master...vibe/canvas-slider`.

1. `tk/api/window_node.h:148-167` (order), `:191-214` (the takers).
2. `dw/worker.cc:647-678`.
3. `dw/interaction.cc:785-805`, `:819-870` (Tab at `:835-852`), `:931-965`.
4. `src/services/org.solibre.display/display-core/core/shortcuts.cc:68-77`,
   `:118-160`.
5. `tk/core/dispatch.cc:238-258`, `:326-343`.
6. `tk/core/field_texts.cc:250-276`.
7. `tk/core/text_keys.cc:69-88`, `:116-132`.
8. `src/services/org.solibre.display/scene/printable.cc:98-100`.
9. `tk/core/widget_node.h:158-163`, `tk/core/widget_node.cc:312-324`.
10. `tk/api/select.cc:111-113`, `:195-207`.
11. `tk/api/search_field.cc:38-51`, `:74-84`.
12. `tk/core/dispatch.cc:262-324`.
13. `tk/core/text_input.cc:445-451`, `tk/core/widget_node.cc:123-129`.
14. `tk/api/dialog.cc:59-83`, `:137-153`.
15. `dw/interaction.cc:409-474`, `:476-538`.
16. `dw/interaction.cc:1056-1069` (keyboard focus), `:1114-1122` (disabled or
    gone).
17. `tk/core/dispatch.cc:221-236`.
18. `tk/api/parts.h:45-51`, `tk/core/edits.cc:281-289`.
19. `dw/focus.cc:85-90`, `dw/frame.cc:332-348`.
20. `src/services/org.solibre.display/protocol/app.kdl:259`.
21. `tk/api/sidebar_list.cc:280`.
22. `dw/interaction.cc:142-147`.

ADR 0039 (`docs/adr/0039-text-editing-lives-in-the-app.md:17-29`) agrees: the
app edits, and keyboard focus stays in the worker.

## Not settled

- No test covers these, so the code alone supports them: a focus key taker
  with a focused `TextField`, Enter in a field inside a dialog, and keypad
  Enter in a plain field on the app's side. The spec should ask for each.
- Typing waits in a queue until the theme's fonts are ready
  (`tk/core/text_input.cc:117-133`), but Enter doesn't (`:445-451`). In that
  short time at startup, `OnSubmitted` could run before the typed text is in
  the field. Read from the code, not seen happening.
