# Tutorial: a window with a label, a field and a button

You will build an app that shows a window with a heading, a field and a
button, and echoes the field's text in the heading when the button is
clicked. It takes about ten minutes.

## 1. Connect

```cpp
#include <solibre/toolkit/toolkit.h>

using namespace solibre::toolkit;

int main() {
  Application application;
  if (!application.Connect()) {
    return 1;   // the display is not there
  }
  return application.Run();
}
```

`Run` gives the status the process exits with. It is 0 once a window has
opened and the last one has gone, and 1 when the connection ends, so this app,
which makes no window yet, keeps running until the connection ends.

## 2. Make a window

```cpp
auto window = application.CreateWindow("Echo", {360, 200}, {240, 160}, true);
if (!window) { return 1; }
```

The sizes are logical units; the display scales them. The title is the
window's title bar text, the second size is the least the user can shrink it
to, and `true` makes it resizable. The application owns the window.

## 3. Add widgets

A window has one content widget, usually a `Column`:

```cpp
auto column = window->get().SetContent(std::make_unique<Column>());
if (!column) { return 1; }
auto &content = column->get();
(void)content.SetPadding(Metric::Units(16));
(void)content.SetGap(Metric::Units(8));

auto &heading = content.Add(std::make_unique<Label>("Echo"))->get();
auto &field = content.Add(std::make_unique<TextField>())->get();
auto &button = content.Add(std::make_unique<Button>("Echo"))->get();
```

`Add` hands the widget to its parent and gives a reference to it, which stays
good until the widget is removed or its window closes. Every setter takes
effect at the next commit, which the event loop makes when your callback
returns.

## 4. Handle a click

```cpp
button.OnClicked([&] {
  (void)heading.SetText("You typed: " + field.Text());
});
```

Callbacks run on the thread of `Run`. A setter that would break a rule gives
an `Error` and changes nothing; here the text is short enough that none can.

## 5. Run

Put `return application.Run();` last. In this first milestone the display's
startup file starts only the demo (`app "org.solibre.demo"`) and the test
client, so an app of your own is run in place of the demo, or in a test over
the fake platform; the window then appears. Closing it does not end `Run`: the app
runs until it calls `Quit` or the desktop asks it to quit.

Next, the [how-to guides](how-to.md) show a list, an animation and an
amending edit, and the [reference](reference.md) lists every call.
