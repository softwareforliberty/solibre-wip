# 48. The state of switches, choices and dividers lives in the app

Amends 0032.

The scene worker changed a switch, a checkbox, a radio group and a split
view's width itself and told the app afterwards, so a hung app's controls
still moved. Two processes then held one state, and each `set-` message
needed a serial to settle which change came last. The state is now the
app's alone, as 0039 decided for text: the worker forwards clicks, keys and
drags, and draws what the app last sent. The cost is that a hung app's
switches, checkboxes, radio groups and dividers stay as they are until it
answers; its clicks, keys and drags wait for it, in order, up to 1,024.

0032 allowed a new node kind only for state the worker must change while the
app is busy, and gave `choice` and `divider` as its two. That reason no
longer holds for them. They and `switch` stay for drawing alone, until the
app also handles the keys these controls take. No new kind may be justified
by them.

The worker still recognizes a pointer click, and counts a button's, while
0039 has the toolkit count presses in text and grids. A click is input: it
needs the layout on screen at the press and the release, which the worker
has. Only in text and grids does the count change something the app holds,
such as the selection.

## Considered options

- **The worker moves the control at once and the app corrects it** (as
  before): it looks right during a hang, but shows a state the app may
  refuse, and needs the serials.
- **The toolkit recognizes clicks from raw presses:** it would need the
  worker's layout, or a round trip for it, and would judge a release against
  a layout newer than the one the user saw.
- **Removing the three kinds now:** they also carry the keys and the focus
  that the worker still handles, so they would have to be rebuilt twice.

## Consequences

- After a hang, a control's handler hears only the state its waiting clicks
  end in: two clicks on a switch run nothing. A divider's handler still hears
  each width.
- The focus stays in the worker, so the toolkit asks for a radio group's ring
  to follow its selection, and the worker moves it only if the focus is still
  inside the group.
- A dropped click leaves nothing wrong on screen: the screen shows the app's
  state.
