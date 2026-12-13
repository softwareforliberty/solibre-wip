# System Settings

For its users. System Settings is the app that changes how the whole system looks.
It has one window and one control, a `Dark mode` switch: turn it on and every
window, the bar, the dock and the screen behind them turn dark at once; turn it
off and they turn light again. There is no Apply or Cancel, and the choice is kept,
so the next start of the system shows it from the first frame.

It starts from its tile in the dock, the second tile, between Files and Text
Editor.

## The pages

| Page | Read it to |
| --- | --- |
| [Tutorial](tutorial.md) | switch the system to dark mode, step by step, and see that it is kept |
| [How-to guides](how-to.md) | switch with the keyboard, open the window again, see why a switch fails |
| [Reference](reference.md) | look up the window, the switch, the messages and the right the app holds |
| [Explanation](explanation.md) | understand why only this app may change the look, and what waits when it is stopped |

## Also

- [The spec](../../../../docs/specs/system-settings/spec.md) says exactly what System
  Settings does, and [the design](../../../../docs/specs/system-settings/design.md)
  how it is built; [the decision record](../../../../docs/adr/0014-app-rights-are-claimed-in-the-manifest-and-honoured-for-built-in-bundles.md)
  says why the right is claimed in the manifest.
- [The toolkit's docs](../../../libraries/org.solibre.toolkit/docs/README.md) cover the
  `Switch` it is built on and the variant calls.
- [The docs index](../../../../docs/README.md) links the docs of every component.
