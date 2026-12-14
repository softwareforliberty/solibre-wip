# The display

For theme and toolkit authors. The display bundle is the core that owns the
screen and the input, the helpers that hold what needs privilege, and the scene
workers that lay out, draw and animate each app's windows. It draws everything:
an app sends a tree of boxes and text, never pixels (apart from an image).

## The pages

| Page | Read it to |
| --- | --- |
| [Tutorial](tutorial.md) | change the theme and the startup file and see the result |
| [How-to guides](how-to.md) | add a colour, a role or a font, start an app at boot, make an app open text files, let an app change the variant, show editable text, set the scale or the keyboard |
| [Reference](reference.md) | look up the theme file's nodes and roles, the startup file, the settings, the `app` interface, the `switch` node, the theme right and the stored variant, text areas, the text keys and opening documents |
| [Explanation](explanation.md) | understand why the service draws everything, how the processes fit, why the worker holds a text area's text, why the core opens documents and why it keeps the variant |

## Also

- [The spec](../../../../docs/specs/toolkit-demo/spec.md) and
  [design](../../../../docs/specs/toolkit-demo/design.md) of the toolkit and
  demo task, [display-core](../../../../docs/specs/display-core/spec.md),
  [scene-workers](../../../../docs/specs/scene-workers/spec.md) and
  [seat-helper-split](../../../../docs/specs/seat-helper-split/spec.md) and
  [text-editor](../../../../docs/specs/text-editor/spec.md) and
  [system-settings](../../../../docs/specs/system-settings/spec.md) say
  exactly what each part does.
- [The toolkit's docs](../../../libraries/org.solibre.toolkit/docs/README.md) are for
  writing an app, and [the demo's](../../../applications/org.solibre.demo/docs/README.md) show
  one running.
- [The docs index](../../../../docs/README.md) links the docs of every component.
