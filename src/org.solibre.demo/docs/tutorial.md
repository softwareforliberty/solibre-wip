# Tutorial: run the demo and try it

You will start the OS, find the demo's window and try each of its parts. It
takes about five minutes.

## 1. Start it

Run `make run`. QEMU opens, the OS boots, and the display shows a card titled
`Solibre` with a field and a `Dark` button, a menu bar along the top and a dock
along the bottom. Click the demo's tile in the dock, the orange one named
Toolkit Demo. Its window opens at the top left, titled `Toolkit Demo`.

## 2. Point and click

Move the pointer over `Count`: it lights up. Press it: it darkens. Release, and
`Clicks: 1` becomes `Clicks: 2`, or whatever the count was plus one. The
`Disabled` button next to it never reacts.

## 3. Type

Click the first field and type `Hello`. The line under it, `You typed: Hello`,
follows each key. The caret moves with Left and Right, Home and End; Ctrl+Left
jumps a word. In the second field, which takes digits only, letters are
refused.

Press Tab to move between the controls; the focused one has a ring. Space presses
a focused button.

## 4. Scroll the list

The list at the bottom has 1,000 rows. Turn the wheel over it, or drag its thumb
(the bar appears when the pointer is near), or click above or below the thumb
to move a page.

## 5. Watch the progress bar

The bar under the buttons moves back and forth by itself. It is animated by the
scene worker, not by the demo.

## 6. Resize

Drag the window's bottom-right corner. The paragraph reflows, the list gets
shorter, and nothing overflows its box, down to the minimum of 360 by 480 units.

Next, the [how-to guides](how-to.md) show how to freeze and kill the demo.
