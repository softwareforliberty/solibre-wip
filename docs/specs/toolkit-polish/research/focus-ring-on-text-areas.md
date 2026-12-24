# When should a focused control not draw a focus ring, and why does an editor's main typing area show none?

Checked: 2026-12-24, against: WCAG 2.2 Understanding documents (current
W3C pages); CSS Selectors Level 4 Editor's Draft; Apple HIG "Focus and
selection" (current, change log to 2023-10-24) and Apple Human Interface
Guidelines 2008-06-09 PDF; AppKit documentation (current) and AppKit as
installed on macOS 27.3.1; Microsoft Learn (Win32 UX Guide for Windows 7,
WinUI docs, UWP API docs); microsoft-ui-xaml `main` (commit 8463f451);
GTK `main` (GitHub mirror, `_common.scss` last commit ef1d7692);
libadwaita `main` (50e46391); qtbase `dev` (9e6872a9); KDE Breeze
`master`; GNOME HIG and KDE HIG (current web pages).

## Answer

No platform guideline names "the main document area of an editor" as a
no-ring case. What the sources do say is this. **A text input already shows
focus with its caret.** WCAG gives the caret as a valid focus indicator. It
also says a large editing region, such as a word processor or code editor,
is not a "user interface component", so it needs only a caret, not a ring.
**Every toolkit gets the TextEdit/Notepad look the same way: the multi-line
text view simply draws no ring of its own.** AppKit's NSTextView has an
empty focus-ring mask. GTK and libadwaita give `textview` no focus-ring
rule. Qt's Fusion and Breeze styles draw no focus highlight on a frameless
QTextEdit or QPlainTextEdit. WinUI's TextBox and RichEditBox turn the
system focus visual off and show focus with a border change and the caret.
Single-line fields, in contrast, keep a ring or highlight whenever they
have focus, on every platform checked. Buttons and other non-text controls
show a ring only after keyboard navigation.

## Findings

### 1. Design guidelines and standards

- **WCAG 2.4.7, Focus Visible (Understanding document):** "When text fields
  receive focus, a vertical bar is displayed in the field, indicating that
  the user can insert text, OR all of the text is highlighted" is listed as
  an example of meeting the criterion. So the caret counts as a focus
  indicator. [1]
- **WCAG 2.4.7:** "User agents may optimize when the focus indicator is
  shown, such as only showing it when a keyboard is used. Authors are
  responsible for providing at least one mode of operation where the focus
  is visible." [1]
- **WCAG 2.4.13, Focus Appearance (Understanding document), section "Where
  something with focus is not a user interface component":** "Some pages
  contain very large editing regions, such as web implementations of word
  processors and code editors. Unlike a textarea element, which is a user
  interface component, these large editing regions do not typically meet
  the definition of user interface components … where the region is not
  perceived as a single control, it is not covered by this success
  criterion. The web page will still need to provide an insertion point
  (caret indicator) in such editing regions in order to meet the
  requirements of 2.4.7 Focus Visible." This is the only primary source
  found that names the editor-document case directly. [2]
- **CSS `:focus-visible` heuristics (Selectors 4, non-normative):** The UA
  should indicate focus when the user has asked to always see it, "If the
  element supports keyboard input (such as an input element …), indicate
  focus", and after keyboard interaction. It should not indicate focus
  after pointer interaction when "the focused element does not support
  keyboard input". So on the web, text inputs *always* match
  `:focus-visible`. This is the opposite of the editor-document case. In
  browsers, editing regions avoid a ring through author or UA styling, not
  through this heuristic. [3]
- **Apple HIG, Focus and selection (current):** "In general, use a focus
  ring for a text or search field, but use a highlight in a list or
  collection." It also says to rely on system focus effects. It does not
  mention text views or document areas. [4]
- **Apple HIG 2008, Keyboard Focus and Navigation (pp. 109–110):** Focus
  goes to "text entry fields, list boxes that support type-ahead, scrolling
  lists, column views, and list views", and "Focus is indicated with a
  ring". The figures show a text field and a scrolling list. There is no
  statement about multi-line text views. [5]
- **Microsoft Win32 UX Guide (Windows 7), Keyboard:** "Always show the input
  focus indicator. Exception: You can temporarily suppress the input focus
  indicator if: The input focus indicator is visually distracting (as with
  a large list view not in Details view) … The input focus indicator is
  displayed upon any keyboard input." Focus is described as "a dotted
  rectangle called the focus rectangle". Text boxes and carets are not
  addressed. [6]
- **Microsoft WinUI, Keyboard interactions:** "A focus visual: Is shown when
  a UI element receives focus from a keyboard and/or gamepad/remote
  control". [7] The visual is configurable per control, and "To turn off
  focus visuals on the control entirely, simply disable
  UseSystemFocusVisuals … whether or not the app-developer wishes to have
  the focus visuals at all, is determined on a per-control basis." [8]
- **GNOME HIG, Keyboard:** says nothing on focus indicators or text views.
  [9] **KDE HIG, Accessibility:** "each item with active focus looks
  visibly different from selected items in inactive views", and "Avoid
  blinking UI elements other than the text insertion point". It has no
  rule on rings for text areas. [10]

### 2. How each platform does it

**AppKit (TextEdit)**

- `NSView.focusRingType`: set it to `.none` to disable a view's ring. AppKit
  says to do so "only … when you want the view to draw its own focus ring,"
  for example when "the view uses its background color to indicate focus
  or … does not have sufficient space". [11]
- The ring's shape comes from `focusRingMaskBounds` and
  `drawFocusRingMask()`. "The default value of this property is
  NSZeroRect", and a view should "Override this property if your view
  requires the display of a focus ring." A view that does not override it
  gets no ring. [12]
- A probe of AppKit on this Mac (macOS 27.3.1) gave these results:
  - NSTextView: `focusRingMaskBounds` = (0,0,0,0), even while it is first
    responder in a window, so the text view itself supplies no ring.
  - NSScrollView: returns its own bounds, so a scroll view *can* carry a
    ring for its document view.
  - All views report `focusRingType` = default (0) and class default
    `.exterior` (2).
  [13]
- TextEdit's `DocumentWindow.nib` holds a `ScalingScrollView` (an
  NSScrollView subclass) and no focus-ring key. Keyed archives leave out
  default values, so the nib does not set a ring type. TextEdit's text
  view is not in the nib; it is created in code. [14]
- **Not confirmed:** why the NSScrollView around TextEdit's text view
  draws no ring even though its mask is non-zero. See "Not settled".

**WinUI / UWP (and modern Windows apps)**

- `Control.UseSystemFocusVisuals`: "true if the control uses focus visuals
  drawn by the system; false if the control uses focus visuals defined in
  the ControlTemplate … all XAML framework controls set this property to
  true in their ControlTemplate". [15]
- TextBox does not use the system focus visual. Its default style sets
  `UseSystemFocusVisuals` to `{ThemeResource
  IsApplicationFocusVisualKindReveal}`, which is true only in the Reveal
  (10-foot) focus mode. Its `Focused` visual state changes the border's
  brush (`TextControlBorderBrushFocused`, which maps to
  `TextControlElevationBorderFocusedBrush`), the border's thickness and the
  background. The caret then shows where typing goes.
  `TextBox_themeresources.xaml` lines 29, 195 and 291–310. [16]
- RichEditBox has the same setter (`RichEditBox_themeresources.xaml` line
  20). Button uses `{StaticResource UseSystemFocusVisuals}` instead (lines
  166 and 309). [16]

**Win32**

- `DrawFocusRect` draws "a rectangle in the style used to indicate that the
  rectangle has the focus". Controls call it themselves. [17]
- A window "should create a caret only when it has the keyboard focus or is
  active" and "should destroy the caret before losing the keyboard focus".
  [18]
- Focus rectangles are hidden or shown per window tree with the
  `UISF_HIDEFOCUS` state in `WM_CHANGEUISTATE` and `WM_UPDATEUISTATE`. With
  `UIS_INITIALIZE`, "if the last input came from the mouse, the system will
  hide the keyboard cues … if the last input came from the keyboard, the
  system will show the keyboard cues." [19]
- **Not confirmed from a primary source:** that the EDIT and RichEdit
  controls draw no focus rectangle, only a caret, and which control
  today's Notepad uses. Microsoft's pages read here don't say. It matches
  the guidance above, but it is not cited.

**GTK 4 and libadwaita (gedit, GNOME Text Editor)**

- GTK's default theme applies the `focus-ring` mixin (a 2px outline,
  default state `focus:focus-visible`) to buttons, icon views and others.
  It applies it to `entry` with `$focus-state: 'focus-within'`, so a
  single-line entry is ringed whenever it has focus. The `textview` rule
  (line 70 onward) has no focus ring, only view colors and a selection
  color that changes on `:focus-within`. (`_drawing.scss` line 12;
  `_common.scss` lines 70–88 and 332.) [20]
- libadwaita, which GNOME Text Editor uses, does the same:
  - `textview` sets `caret-color: currentColor` and view colors, with no
    focus ring (`widgets/_views.scss` lines 20–45).
  - `entry` uses `focus-ring($focus-state: ':focus-within')`
    (`widgets/_entries.scss` line 17).
  - Buttons use the default `:focus:focus-visible` (`_drawing.scss` line
    12).
  [21]
- GtkWindow keeps `focus-visible` up to date: "Whether 'focus rectangles'
  are currently visible in this window. This property is maintained by GTK
  based on user input". [22]
  - In `_gtk_window_update_focus_visible`, on key release, if the key
    press did not move focus (the focused widget is the one from key
    press), it sets `focus-visible` FALSE. If focus moved, it sets it TRUE.
    So typing in a text view hides focus rings, and Tab shows them.
  - The `gtk-keyboard-focus-visible-timeout` setting hides them again after
    a timeout.
  - (`gtk/gtkwindow.c` lines 5034–5061 and 6325–6350.) [23]
- **Not checked:** whether GtkSourceView's own CSS adds anything. GtkSourceView is a
  GtkTextView subclass and uses the `textview` node.

**Qt (QTextEdit, QPlainTextEdit)**

- QAbstractScrollArea, the base of both, sets
  `QFrame::StyledPanel | QFrame::Sunken` (`qabstractscrollarea.cpp` line
  272). QCommonStyle draws a StyledPanel frame as `PE_Frame`
  (`qcommonstyle.cpp`, `CE_ShapedFrame`, around lines 2356–2362). [24]
- **Fusion:**
  - `PE_Frame` draws a plain outline with no focus check
    (`qfusionstyle.cpp` lines 469–481).
  - `PE_FrameLineEdit` draws a highlighted outline whenever
    `State_HasFocus` is set (lines 539–557).
  - Check boxes, radio buttons and push buttons show focus only with
    `State_HasFocus && State_KeyboardFocusChange` (lines 595, 649, 753).
  [25]
- `State_KeyboardFocusChange` is set when the window has
  `Qt::WA_KeyboardFocusChange` (`qstyleoption.cpp` lines 149–150), that
  is, after keyboard focus movement. [26]
- **Breeze (KDE):**
  - `drawFramePrimitive` returns at once, drawing nothing, when the frame
    is neither Sunken nor Raised. So a frameless (`QFrame::NoFrame`) editor
    gets no frame and no focus color.
  - A sunken or raised frame on an input widget does change its outline
    color on `State_HasFocus` (`breezestyle.cpp` lines 3930–3983).
  [27]
- **Not confirmed:** which frame shape KWrite or Kate use for the document
  view.

### 3. The common principle

- **The caret is the focus indicator for text input.** WCAG names it as
  one [1][2]. Win32 ties the caret's life to keyboard focus [18]. Every
  text control checked shows a caret, and the multi-line ones show nothing
  more [13][16][20][21][25].
- **Single-line fields still get a ring or highlight while focused,
  whatever the input device.** This holds for AppKit (per the HIG), GTK and
  libadwaita `entry:focus-within`, Fusion `PE_FrameLineEdit`, and WinUI
  TextBox's focused border state [4][16][20][21][25]. A field is a small
  control among others, so the caret alone is easy to miss.
- **A large editing region that is the window's main content is a
  different case.** WCAG says so explicitly [2]. Toolkits do it by having
  the multi-line text view draw no ring of its own [13][20][21][25][27].
  No platform has a "fills the window" rule. The text view's kind (or its
  frameless style) decides.
- **Non-text controls show rings only after keyboard navigation.** This is
  how CSS `:focus-visible` [3], GTK `focus-visible` [23], Qt
  `State_KeyboardFocusChange` [25][26], Win32 `UISF_HIDEFOCUS` [19] and
  WinUI's "receives focus from a keyboard" [7] all work.

## Options for the Solibre toolkit

| Option | What it means | Matches |
|---|---|---|
| A. Text areas draw no ring; the caret is their indicator | `kTextArea` drops out of `ResolveRing`. Fields keep the ring. | AppKit NSTextView, GTK/libadwaita `textview`, Fusion `PE_Frame`; WCAG 2.4.7/2.4.13 [2] |
| B. Per-node opt-out flag (default ring on) | Like `focusRingType = .none` or `UseSystemFocusVisuals=False`. The Text Editor sets it on its typing area. | AppKit [11], WinUI [8][15], frameless Qt in Breeze [27] |
| C. Ring only after keyboard focus change (focus-visible state per window) | Typing or clicking hides rings, Tab shows them. Fields may stay always-on. | CSS `:focus-visible` [3], GTK [23], Qt [26], Win32 UI state [19], WinUI [7] |
| D. Text kinds show focus with a border or color change instead of a ring | The area's own border or background changes on focus. | WinUI TextBox/RichEditBox [16], Breeze framed views [27], Fusion line edit [25] |

These options can be combined. Platforms usually pair A or D (text views
need no ring) with C (rings for other controls only after keyboard
navigation). B is the escape hatch that AppKit and WinUI both offer on top.
Which combination to adopt is a design decision for the user. Note that A
alone would also remove the ring from small, form-style text areas. On
every platform checked, multi-line text views already draw no ring, so
this matches them.

## Sources

1. W3C, Understanding SC 2.4.7 Focus Visible (WCAG 2.2),
   https://www.w3.org/WAI/WCAG22/Understanding/focus-visible.html, read
   2026-12-24.
2. W3C, Understanding SC 2.4.13 Focus Appearance (WCAG 2.2), section
   "Where something with focus is not a user interface component",
   https://www.w3.org/WAI/WCAG22/Understanding/focus-appearance.html, read
   2026-12-24.
3. CSS WG, Selectors Level 4 Editor's Draft, §9.4 The Focus-Indicated
   Pseudo-class `:focus-visible`,
   https://drafts.csswg.org/selectors-4/#the-focus-visible-pseudo, read
   2026-12-24.
4. Apple HIG, Focus and selection,
   https://developer.apple.com/design/human-interface-guidelines/focus-and-selection
   (read via its JSON data feed), read 2026-12-24.
5. Apple Human Interface Guidelines, 2008-06-09 edition, ch. 8 "Keyboard
   Focus and Navigation", pp. 109–110,
   https://acko.net/files/zoomer/apple-hig-2008.pdf (Apple's PDF, rehosted;
   its provenance was not checked beyond the Apple copyright footer), read
   2026-12-24.
6. Microsoft, Win32 UX Guide: Keyboard,
   https://learn.microsoft.com/en-us/windows/win32/uxguide/inter-keyboard,
   read 2026-12-24.
7. Microsoft, Keyboard interactions (Windows apps), "Focus visuals",
   https://learn.microsoft.com/en-us/windows/apps/design/input/keyboard-interactions,
   read 2026-12-24.
8. Microsoft, Visual feedback, "High Visibility Focus Visuals",
   https://learn.microsoft.com/en-us/windows/apps/design/input/guidelines-for-visualfeedback,
   read 2026-12-24.
9. GNOME HIG, Keyboard,
   https://developer.gnome.org/hig/guidelines/keyboard.html, read
   2026-12-24.
10. KDE HIG, Accessibility, https://develop.kde.org/hig/accessibility/,
    read 2026-12-24.
11. Apple, NSView.focusRingType,
    https://developer.apple.com/documentation/appkit/nsview/focusringtype,
    and NSFocusRingType constants, read 2026-12-24.
12. Apple, NSView.focusRingMaskBounds,
    https://developer.apple.com/documentation/appkit/nsview/focusringmaskbounds,
    read 2026-12-24.
13. A read-only Swift probe of AppKit on macOS 27.3.1 (script piped to
    `swift -`, no files written), run 2026-12-24.
14. `/System/Applications/TextEdit.app/Contents/Resources/Base.lproj/DocumentWindow.nib`
    (NIBArchive key and class strings), macOS 27.3.1, read 2026-12-24.
15. Microsoft, Control.UseSystemFocusVisuals,
    https://learn.microsoft.com/en-us/uwp/api/windows.ui.xaml.controls.control.usesystemfocusvisuals,
    read 2026-12-24.
16. microsoft-ui-xaml `main` @ 8463f451,
    `controls/dev/CommonStyles/TextBox_themeresources.xaml`,
    `RichEditBox_themeresources.xaml` and `Button_themeresources.xaml`,
    https://github.com/microsoft/microsoft-ui-xaml, read 2026-12-24.
17. Microsoft, DrawFocusRect,
    https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-drawfocusrect,
    read 2026-12-24.
18. Microsoft, About Carets,
    https://learn.microsoft.com/en-us/windows/win32/menurc/about-carets,
    read 2026-12-24.
19. Microsoft, WM_CHANGEUISTATE,
    https://learn.microsoft.com/en-us/windows/win32/menurc/wm-changeuistate,
    read 2026-12-24.
20. GTK `main`, `gtk/theme/Default/_common.scss` (last commit ef1d7692) and
    `_drawing.scss`, https://github.com/GNOME/gtk, read 2026-12-24.
21. libadwaita `main` @ 50e46391, `src/stylesheet/widgets/_views.scss`,
    `widgets/_entries.scss` and `_drawing.scss`,
    https://github.com/GNOME/libadwaita, read 2026-12-24.
22. GTK 4 docs, Gtk.Window:focus-visible,
    https://docs.gtk.org/gtk4/property.Window.focus-visible.html, read
    2026-12-24.
23. GTK `main`, `gtk/gtkwindow.c`, lines 5034–5061 and 6304–6350, read
    2026-12-24.
24. qtbase `dev` @ 9e6872a9, `src/widgets/widgets/qabstractscrollarea.cpp`
    line 272 and `src/widgets/styles/qcommonstyle.cpp` `CE_ShapedFrame`,
    read 2026-12-24.
25. qtbase `dev`, `src/widgets/styles/qfusionstyle.cpp`, lines 469–557,
    595, 649 and 753, read 2026-12-24.
26. qtbase `dev`, `src/widgets/styles/qstyleoption.cpp`, lines 147–150,
    read 2026-12-24.
27. KDE Breeze `master`, `kstyle/breezestyle.cpp`, lines 3930–3983,
    https://invent.kde.org/plasma/breeze, read 2026-12-24.

## Not settled

- **No OS guideline names the editor-document case.** Neither Apple, Microsoft,
  GNOME nor KDE has a guideline saying an editor's main text area should
  have no ring. Only WCAG [2] says it, and for the web. The platform
  behavior is shown by code, not by a stated rule.
- **The AppKit scroll view.** NSScrollView reports a non-zero focus mask
  [13], yet TextEdit shows no ring. The condition under which NSScrollView
  draws a ring for its document view is not documented in what was read.
  AppKit is closed source, so this is not confirmed.
- **Win32 EDIT and RichEdit.** That they draw no focus rectangle, and which
  control today's Notepad uses (EDIT, RichEdit or WinUI), is not confirmed
  from a primary source.
- **GtkSourceView, KWrite and Kate.** GtkSourceView's own CSS was not read,
  and the frame shape used by the KWrite or Kate document view was not
  checked.
- **Which option to adopt** is a design choice for the user, not a fact.
