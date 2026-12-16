# How do GUI toolkits show a clickable link in a window: dedicated widget, label mode, or button style, and with what look, cursor, focus, role and click handling?

Checked: 2026-12-16, against: SerenityOS master (5ed64982, 2026-12-15); GTK main and libadwaita main (GitHub mirrors, 2026-12-16); Qt qtbase dev; microsoft-ui-xaml main and the Microsoft Learn "Hyperlinks" page (updated 2026-07-14); url_launcher 6.3.3 and Flutter master; macOS SDK 27.0 AppKit headers and Apple's developer documentation JSON.

## Answer

Most of these toolkits offer both forms. One is a **standalone link control**: GtkLinkButton, AdwLinkRow, WinUI HyperlinkButton, SwiftUI Link and SerenityOS GUI::LinkLabel. The other is **link spans inside a text or label widget**: GtkLabel `<a href>`, QLabel rich text, a WinUI Hyperlink inline in a TextBlock, an NSTextView link attribute and a Flutter TextSpan with a recognizer. The standalone control is a subclass of either the button (GTK, WinUI) or the label (SerenityOS). Qt and AppKit have only the span form. Flutter's framework has only the span building blocks; url_launcher's `Link` wraps whatever widget you build.

Defaults that nearly all of them share:
- **Color:** a link or accent color.
- **Underline:** always shown. SerenityOS is the exception: it underlines only on hover.
- **Cursor:** changes to a pointing hand over the link. The names differ: "pointer" in GTK and CSS, `PointingHandCursor` in Qt, `pointingHandCursor` in AppKit, `Hand` in SerenityOS and WinUI, `SystemMouseCursors.click` in Flutter.
- **Focus:** the link takes keyboard focus with Tab and is activated with Return, and in some toolkits Space.
- **Accessibility:** a "link" role where the toolkit has a role model.
- **Click handling:** a signal or callback that the app can claim. If it doesn't, the platform URI launcher opens the URL.

## Findings

### SerenityOS
- **Kind:** `GUI::LinkLabel` is a dedicated widget that subclasses `GUI::Label`. It has an `on_click` callback and no URL property. [1]
- **Look:** the text uses the palette's `Link` color role (blue in the Default theme). It is underlined only while hovered. It draws a focus rect when focused. There is no visited state in the widget, although the theme defines `VisitedLink=magenta`. [1][2]
- **Cursor:** `set_override_cursor(Gfx::StandardCursor::Hand)` while hovered, but only over the text's width plus 3 px. Otherwise it uses `StandardCursor::None`. [1]
- **Focus and activation:** `FocusPolicy::TabFocus`. Return or Space fires `on_click`, and so does a primary-button mouse down while hovered (on press, not on release). [1]
- **Extras:** a context menu with an open action and Copy, and a tooltip that shows the full text when it is clipped. Nothing opens a URL by default; the app's `on_click` does whatever it wants. The source sets no accessibility role. [1]

### GTK 4
- **Kind:** `GtkLinkButton` is a dedicated widget that subclasses GtkButton. It has no frame (`has_frame=FALSE`), CSS node `button` with class `.link`, and state flag `LINK`. [3]
- **Cursor:** set with `gtk_widget_set_cursor_from_name(..., "pointer")`. [3]
- **Role and tooltip:** `GTK_ACCESSIBLE_ROLE_LINK`. A tooltip shows the URI. [3]
- **Click:** emits `activate-link`. If no handler returns TRUE, the default handler launches the URI with `GtkUriLauncher` (or `GtkFileLauncher` for files) and sets `visited`. [3]
- **Visited:** a `visited` property switches the state flag LINK to VISITED and sets `GTK_ACCESSIBLE_STATE_VISITED`. [3]
- **Label mode:** `GtkLabel` markup `<a href title class>` renders links "with colored, underlined text", and `title` becomes a tooltip. Each link gets a CSS subnode `link` with state link or visited. [4]
- **Label links, cursor and keyboard:** the label switches the cursor to "pointer" over a link and to "text" otherwise. Labels with links take focus, Tab and Shift-Tab move between the links, and Enter activates. The context menu opens with the Menu key, and Ctrl-C copies the URI. [4]
- **Label links, click and role:** `activate-link` again falls back to `GtkUriLauncher`. The label's own role stays `LABEL`, and each link is exposed as a `GtkAccessibleHyperlink`. [4]
- **Default theme:** `link` and `button.link` get `color: $link_color; text-decoration: underline` (always), a separate `:visited` color, a lighter color on `:hover`, and a focus ring. [5]

### libadwaita
- **CSS:** the same as GTK. `link` and `button.link` are always underlined, with a `$link_visited_color` for visited links and a lighter color on hover. [6]
- **About dialog:** the website, support and issue links are `AdwLinkRow`s, which are boxed-list rows with an `adw-external-link-symbolic` suffix icon and the role `GTK_ACCESSIBLE_ROLE_LINK`. [7][8]
- **AdwLinkRow behavior:** `activate-link` defaults to `GtkUriLauncher`, and the row has a `visited` state. [8]
- **Dialog signal:** the dialog re-emits its own `activate-link(uri)`, so an app can intercept every link in the dialog. [7]

### Qt
- **No dedicated link widget.** It is a mode of `QLabel` rich text `<a href>`. [9][10]
- **Look:** an anchor with a non-empty href gets `color: palette(link)` and `text-decoration: underline` by default. [11]
- **Colors and visited state:** `QPalette::Link` defaults to `Qt::blue` and `LinkVisited` to `Qt::magenta`, but rich text does not use `LinkVisited`, so in practice there is no visited state. [12]
- **Cursor:** `Qt::PointingHandCursor`, while hovering an anchor. [9]
- **Signals:** `linkHovered(QString)` and `linkActivated(QString)`. [9]
- **Opening URLs:** `openExternalLinks` (default false) calls `QDesktopServices::openUrl()` instead of emitting `linkActivated`. [9][10]
- **Interaction flags and focus:** the default text interaction flags are `LinksAccessibleByMouse`. Adding `LinksAccessibleByKeyboard` sets focus policy `StrongFocus`. Tab and Shift-Tab then move between anchors (`focusNextPrevChild` → `setFocusToNextOrPreviousAnchor`), and Return or Enter activates the selected anchor. Space does not activate. [9][10]
- **Accessibility:** QLabel's accessible role is `StaticText`, not Link. [13]
- **QCommandLinkButton is not a hyperlink.** It is a "Vista style command link button": a flat-looking push button with an arrow icon and a description line. [14]

### WinUI
- **Two forms:** `HyperlinkButton`, which is "a specialized Button control", and an inline `Hyperlink` text element (not a Control) inside a TextBlock or RichTextBlock. [15]
- **Navigation:** both have `NavigateUri` and `Click`. With `NavigateUri` set, the system launches the handler that is registered for the scheme (the default browser for http/https), asynchronously, and `Click` cannot cancel it. `file:` is blocked. For in-app actions you leave `NavigateUri` unset and handle `Click`. [15]
- **Look:** underlined by default (HyperlinkButton only when its Content is a string), in the system accent color. [15]
- **HyperlinkButton theme:** foreground `AccentTextFillColorPrimaryBrush`. On pointer-over the foreground changes to `AccentTextFillColorSecondaryBrush` and a subtle background appears. System focus visuals are on. [16]
- **Inline Hyperlink, cursor:** TextBlock and RichTextBlock set `MouseCursorHand` over a hyperlink, and the I-beam or the default cursor elsewhere. [17]
- **Inline Hyperlink, keyboard:** it takes focus and navigates on key-up of Return or Space (`IsLinkNavigationKey`). [18]
- **Accessibility:** both forms report `AutomationControlType_Hyperlink`. [19]
- **Visited state:** none in the sources read.

### AppKit
- **No dedicated link widget and no link-style NSButton.** The `NSButton.BezelStyle` cases are push, disclosure, toolbar, accessory bar, help, badge, circular, small square and glass, plus deprecated ones. [20]
- **Links are a text attribute:** `NSAttributedString.Key.link` (`NSLinkAttributeName`) takes an NSURL or NSString. [21]
- **NSTextView look:** `linkTextAttributes` are applied as temporary attributes to linked text. Per the header, the defaults are "blue color, single underline, and the pointing hand cursor" (`NSCursor.pointingHandCursor`). [22]
- **Click:** a click calls `clickedOnLink:atIndex:`, which sends the delegate `textView:clickedOnLink:atIndex:`. The delegate returns YES if it handled the click, or NO "to allow the next responder to handle it". [22][23]
- **Accessibility:** there is an `NSAccessibilityLinkRole`. `NSAccessibilityVisitedAttribute` is new in macOS 26. [24]

### SwiftUI
- **Kind:** `Link` is a dedicated control ("A control for navigating to a URL") with a title or label view, displayed "as a link-styled view". [25]
- **Click:** it opens through the `openURL` environment action. By default that opens a Universal Link in its app, or the URL in the default browser; an app overrides it with a custom `OpenURLAction`. The same action serves Markdown and attributed-string links in `Text`. [25][26]

### Flutter
- **Framework:** no link widget was seen. `TextSpan` with a `recognizer` defaults its `mouseCursor` to `SystemMouseCursors.click`. That cursor maps to `pointingHandCursor` on macOS, `pointer` on Linux and the web, and `IDC_HAND` or `CoreCursorType::Hand` on Windows. [27][28]
- **url_launcher's `Link` (first-party package):** a builder wrapper that passes `followLink` to whatever widget you build, so its look is yours. On native platforms it pushes a route if the URI has no scheme, and otherwise calls `launchUrl` (in an external app by default). The web delegate wraps the widget in `Semantics(link: true)`. [29][30]

### Cursor names
- **Names:** "pointer" in GTK, CSS and Linux; PointingHandCursor in Qt; pointingHandCursor in AppKit; StandardCursor::Hand in SerenityOS; MouseCursorHand or CoreCursorType::Hand in WinUI; SystemMouseCursors.click in Flutter. [1][3][9][17][22][28]
- **Solibre:** its display protocol today has only `arrow` (0) and `text` (1) in `cursor-shape`. [31]

## Sources

1. SerenityOS `Userland/Libraries/LibGUI/LinkLabel.h` and `LinkLabel.cpp`, master, https://raw.githubusercontent.com/SerenityOS/serenity/master/Userland/Libraries/LibGUI/LinkLabel.cpp, read 2026-12-16.
2. SerenityOS `Base/res/themes/Default.ini` (Link, ActiveLink, VisitedLink) and `Userland/Libraries/LibGfx/StandardCursor.h`, master, read 2026-12-16.
3. GTK `gtk/gtklinkbutton.c` (class docs and lines 230–244, 350–382, 521–550, 725–750), main, https://raw.githubusercontent.com/GNOME/gtk/main/gtk/gtklinkbutton.c, read 2026-12-16.
4. GTK `gtk/gtklabel.c` ("Links" doc section, lines 351–370, 775–806, 2222–2249, 2876), main, read 2026-12-16.
5. GTK `gtk/theme/Default/_common.scss` (lines 1030–1075, `%link`, `link`, `button.link`), main, read 2026-12-16.
6. libadwaita `src/stylesheet/widgets/_links.scss`, main, read 2026-12-16.
7. libadwaita `src/adw-about-dialog.c` (website, support-url and issue-url docs; `activate_link_cb`; `row_activate_link_cb`) and `src/adw-about-dialog.ui` (`AdwLinkRow id="website_row"`), main, read 2026-12-16.
8. libadwaita `src/adw-link-row.c` (lines 152–173, 318, 367–371, 432–456), main, read 2026-12-16.
9. Qt `src/widgets/widgets/qlabel.cpp` (openExternalLinks docs at 636–663, setTextInteractionFlags at 670–690, focusNextPrevChild at 918, linkHovered cursor at 1612–1631), qtbase dev, read 2026-12-16.
10. Qt `src/widgets/widgets/qwidgettextcontrol.cpp` (Return/Enter at 1225–1240, activateLinkUnderCursor at 2881–2947, setFocusToNextOrPreviousAnchor at 3007), qtbase dev, read 2026-12-16.
11. Qt `src/gui/text/qtexthtmlparser.cpp` `standardDeclarationForNode`, `Html_a` (lines 2051–2080), qtbase dev, read 2026-12-16.
12. Qt `src/gui/kernel/qpalette.cpp` color-role docs for Link and LinkVisited (lines 519–532), qtbase dev, read 2026-12-16.
13. Qt `src/widgets/accessible/qaccessiblewidgetfactory.cpp` (QLabel → QAccessibleDisplay) and `simplewidgets_p.h` (default role `QAccessible::StaticText`), qtbase dev, read 2026-12-16.
14. Qt `src/widgets/widgets/qcommandlinkbutton.cpp` class docs, qtbase dev, read 2026-12-16.
15. Microsoft Learn, "Hyperlinks – Windows apps", https://learn.microsoft.com/en-us/windows/apps/design/controls/hyperlinks (updated 2026-07-14), read 2026-12-16.
16. microsoft-ui-xaml `controls/dev/CommonStyles/HyperlinkButton_themeresources.xaml`, main, read 2026-12-16.
17. microsoft-ui-xaml `dxaml/xcp/core/text/TextBlock/TextBlock.cpp` (lines 3478–3511) and `RichTextBlock/RichTextBlock.cpp` (lines 2995–3018), main, read 2026-12-16.
18. microsoft-ui-xaml `dxaml/xcp/core/text/TextBlock/Hyperlink.cpp` (KeyUp listener and `IsLinkNavigationKey`, lines 333–418), main, read 2026-12-16.
19. microsoft-ui-xaml `dxaml/xcp/dxaml/lib/HyperlinkButtonAutomationPeer_Partial.cpp` (line 89) and `HyperlinkAutomationPeer_Partial.cpp` (line 43), main, read 2026-12-16.
20. Apple, NSButton.BezelStyle topics, https://developer.apple.com/documentation/appkit/nsbutton/bezelstyle-swift.enum, read 2026-12-16.
21. Apple, NSAttributedString.Key.link, https://developer.apple.com/documentation/foundation/nsattributedstring/key/link, read 2026-12-16.
22. macOS SDK 27.0 `AppKit.framework/Headers/NSTextView.h` (lines 211–212, 356–357, 607), read 2026-12-16.
23. Apple, `textView(_:clickedOnLink:at:)`, https://developer.apple.com/documentation/appkit/nstextviewdelegate/textview(_:clickedonlink:at:), read 2026-12-16.
24. macOS SDK 27.0 `AppKit.framework/Headers/NSAccessibilityConstants.h` (lines 100 and 544) and `NSCursor.h` (line 71), read 2026-12-16.
25. Apple, SwiftUI `Link`, https://developer.apple.com/documentation/swiftui/link, read 2026-12-16.
26. Apple, SwiftUI `OpenURLAction`, https://developer.apple.com/documentation/swiftui/openurlaction, read 2026-12-16.
27. Flutter `packages/flutter/lib/src/painting/text_span.dart` (mouseCursor default, lines 84–92 and 197), master, read 2026-12-16.
28. Flutter `packages/flutter/lib/src/services/mouse_cursor.dart` (`SystemMouseCursors.click` platform mapping, lines 443–449), master, read 2026-12-16.
29. url_launcher 6.3.3 `lib/src/link.dart` (Link class, `DefaultLinkDelegate._followLink`), https://raw.githubusercontent.com/flutter/packages/main/packages/url_launcher/url_launcher/lib/src/link.dart, and https://pub.dev/documentation/url_launcher/latest/link/Link-class.html, read 2026-12-16.
30. url_launcher_web `lib/src/link.dart` (`Semantics(link: true)`, lines 119–122), main, read 2026-12-16.
31. Project file `src/services/org.solibre.display/protocol/worker.kdl` (lines 17–20 and 144–147), read 2026-12-16.

## Not settled

- **WinUI HyperlinkButton cursor and visited state:** whether a WinUI HyperlinkButton (as opposed to an inline Hyperlink) shows the hand cursor. Its control code is not in the public tree I searched, only its style and automation peer. No visited state was found for either WinUI form.
- **HyperlinkButton keys:** whether HyperlinkButton activates on Space as well as Return. As a Button subclass it presumably does, but I did not read that code.
- **AppKit fallback when the delegate declines:** what NSTextView does when the delegate returns NO, or there is no delegate. It is commonly said to open the URL with NSWorkspace, but neither the header nor the doc page I read says so.
- **AppKit focus and NSTextField:** how NSTextView or NSTextField links take keyboard focus. Also the conditions under which NSTextField makes links clickable (commonly given as selectable plus `allowsEditingTextAttributes`). Neither was confirmed from a primary source.
- **SwiftUI Link details:** its default cursor, focus behavior and accessibility role are not stated on the doc pages read.
- **Flutter framework:** that the widgets, material and cupertino libraries have no link widget comes from not finding one, not from an exhaustive listing. The GitHub contents API returned nothing for those directories.
- **Library versions:** GTK and libadwaita were read at `main`, not at a tagged release. AdwLinkRow is copyright 2025, so it is recent, and older libadwaita About dialogs may build these rows differently.
