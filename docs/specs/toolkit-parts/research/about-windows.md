# What does each platform's standard About window show, and how does an app use it?

Checked: 2026-12-16, against the AppKit headers in the installed macOS SDK
(CommandLineTools MacOSX.sdk) and Apple's developer documentation; libadwaita
docs "main" (1.11.alpha; AdwAboutDialog since 1.5); SerenityOS master at
5ed64982 (2026-12-15); Qt qtbase v6.10.0 source.

## Answer

All four show the About window **inside the app's own process**, built by the
toolkit from data the app supplies or the toolkit reads from the app's
metadata. macOS shows icon, name, "Version X (build)", one copyright line and
an optional credits area (Credits.rtf/.rtfd/.html), each overridable by an
options dictionary and otherwise read from Info.plist (CFBundleName,
CFBundleShortVersionString, CFBundleVersion, NSHumanReadableCopyright).
libadwaita's AdwAboutDialog is the richest: name, icon, developer name,
version, release notes, comments, website, support and issue URLs, extra
links, credits (developers, designers, artists, documenters, translators,
extra sections), acknowledgements, copyright, license type or custom
license, extra legal sections, debug info (savable), other apps; it can fill
most of these from the AppStream metainfo. SerenityOS shows only icon, name,
"SerenityOS", the OS version and the OS copyright, via a stock "About <App>"
action an app adds to its Help menu. Qt's `QMessageBox::about` is a plain
message box with a caller-supplied title and rich text, plus the window icon;
`aboutQt` shows Qt's own version and licensing.

## Findings

### (a) AppKit

- Two methods on `NSApplication`: `orderFrontStandardAboutPanel:(id)sender`
  (an action method) and `orderFrontStandardAboutPanelWithOptions:(NSDictionary *)`. [1]
  The first calls the second with `nil`. [3]
- Option keys (`NSAboutPanelOptionKey`, macOS 10.13+) and their defaults: [1][4]
  - `Credits` (NSAttributedString), shown in the info area: default is the
    contents of `Credits.rtf` (or `.rtfd`, `.html`) in the main bundle;
    otherwise blank. Built against the 10.15 SDK or newer, credits render in
    dark appearance with adaptive color mapping.
  - `ApplicationName` (NSString): default `CFBundleName` (localizable),
    fallback the process name.
  - `ApplicationIcon` (NSImage): default `[NSImage imageNamed:@"NSApplicationIcon"]`,
    otherwise a generic icon.
  - `Version` (NSString, the build number, e.g. "58.4"): default
    `CFBundleVersion`; blank if missing. Shown as "Version 58.4", or
    "Version 1.0 (58.4)" when an application version is also present.
  - `ApplicationVersion` (NSString, the marketing version, e.g. "1.0"):
    default `CFBundleShortVersionString`; prefixed with "Version" if it looks
    like a number.
- An extra string key `@"Copyright"` (not in the enum) gives one line of
  copyright; default `NSHumanReadableCopyright` from the localized
  Info.plist; otherwise blank. [2]
- The panel belongs to the app's own `NSApplication` and reads the app's
  `[NSBundle mainBundle]`, so it runs in the app's process, not in a system
  service. [1]
- Apple's HIG puts "About *YourAppName*" first in the app menu, followed by a
  separator, and says it "Displays the About window for your app, which
  includes copyright and version information". Use a short name of 16
  characters or fewer, with no version number. [5]
- Qt follows the same convention: an action with `QAction::AboutRole` is moved
  to the About item of the macOS app menu, and its text becomes
  "About <application name>", with the name taken from Info.plist. [9]

### (b) libadwaita AdwAboutDialog (since 1.5)

- Properties: `application-icon`, `application-name`, `developer-name`,
  `version`, `comments` (long description; Pango markup and links),
  `website`, `support-url`, `issue-url`, `release-notes` (AppStream
  description markup: paragraphs, ordered and unordered lists, emphasis,
  inline code; no nested lists), `release-notes-version`, `developers`,
  `designers`, `artists`, `documenters`, `translator-credits`, `copyright`,
  `license-type` (a `GtkLicense` value), `license` (custom text),
  `debug-info` (plain text), `debug-info-filename`, `appdata-resource-path`
  (1.9), `other-apps-title` (1.10). [6]
- Pages: the main page (icon, name, developer, version, Support and Report an
  Issue links, other apps); What's New (release notes); Details (comments,
  website, extra links); Troubleshooting (debug info, which the user can save
  to a file); Credits (developers, designers, artists, documenters,
  translators, with empty sections hidden, plus extra sections);
  Acknowledgements (for non-code contributors such as backers); Legal
  (copyright and license of the app, plus sections for other modules). [6]
- Methods: `add_credit_section`, `add_acknowledgement_section`,
  `add_legal_section` (e.g. for dependencies), `add_link` (an extra link on
  Details), and an "other apps" entry point (1.10). [6]
- `adw_about_dialog_new_from_appdata(resource_path, release_notes_version)`
  fills `application-icon` (from `<id>`), `application-name` (`<name>`),
  `developer-name` (`<developer><name>`), `version` (latest release),
  `website` (`<url type="homepage">`), `support-url` (`<url type="help">`),
  `issue-url` (`<url type="bugtracker">`) and `license-type`
  (`<project_license>`, or `GTK_LICENSE_CUSTOM` if it is not a known one).
  If `release_notes_version` is given, it also sets `release-notes` from that
  release's description. [7]
- The app creates the dialog itself and presents it over its window (it is an
  `AdwDialog`), so it runs in the app's process. [6]

### (c) SerenityOS

- `GUI::AboutDialog::show(name, version, icon = nullptr, parent_window = nullptr, window_icon = nullptr)`
  builds and runs (`exec()`, so modal) a fixed 413x204, non-resizable dialog
  titled "About <name>". [8]
- Its layout (AboutDialog.gml): the OS brand banner; the app icon (hidden if
  null); the name in bold; the line "SerenityOS" (hidden when the name is
  "SerenityOS"); the version; a fixed line
  "Copyright © the SerenityOS developers, 2018-2026"; and an OK button.
  The app supplies no copyright, credits, license or links. [8]
- `GUI::CommonActions::make_about_action(app_name, app_icon, parent)` makes an
  action with text "&About <app_name>", the 16 px icon, and the status tip
  "Show application about box". It shows the dialog with the 32 px icon and
  `Core::Version::read_long_version_string()`, which is
  "Version <uname release> revision <uname version (git hash)>". This is the
  **OS** version, not the app's own version. [8]
- Apps add it as the last item of their Help menu, e.g. Calculator:
  `help_menu->add_action(GUI::CommonActions::make_about_action("Calculator"_string, app_icon, window));`
  after the Command Palette and Help actions. [8]

### (d) Qt

- `QMessageBox::about(parent, title, text)` shows an Information-style message
  box with the caller's title and (rich) text and no standard buttons other
  than OK. Its icon is the box's window icon (the parent's icon, then the
  top-level window's, then the active window's, and finally the Information
  icon), scaled to 64 px. It is modeless on macOS, where a second call with
  the same text re-raises the existing box. Elsewhere it is modal (`exec()`). [9]
- `QMessageBox::aboutQt(parent, title)` shows the Qt logo, the title (default
  "About Qt"), "This program uses Qt version <QT_VERSION_STR>", and Qt's fixed
  licensing, copyright and trademark text with links to qt.io and
  qt.io/licensing. [9]
- Neither reads app metadata: the app writes the whole text. On macOS, a
  `QAction` with `AboutRole` or `AboutQtRole` is moved into the app menu. [9]

## Sources

1. AppKit `NSApplication.h`, `NSAboutPanelOptionKey` and the
   `NSStandardAboutPanel` category,
   /Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/System/Library/Frameworks/AppKit.framework/Headers/NSApplication.h
   lines 552-569, read 2026-12-16.
2. Apple docs, `orderFrontStandardAboutPanel(options:)`,
   https://developer.apple.com/documentation/appkit/nsapplication/orderfrontstandardaboutpanel(options:)
   (read as its JSON data), read 2026-12-16.
3. Apple docs, `orderFrontStandardAboutPanel(_:)`,
   https://developer.apple.com/documentation/appkit/nsapplication/orderfrontstandardaboutpanel(_:),
   read 2026-12-16.
4. Apple docs, `NSApplication.AboutPanelOptionKey`,
   https://developer.apple.com/documentation/appkit/nsapplication/aboutpaneloptionkey,
   read 2026-12-16.
5. Apple Human Interface Guidelines, "The menu bar", App menu table,
   https://developer.apple.com/design/human-interface-guidelines/the-menu-bar,
   read 2026-12-16.
6. libadwaita docs (main, 1.11.alpha), `Adw.AboutDialog`,
   https://gnome.pages.gitlab.gnome.org/libadwaita/doc/main/class.AboutDialog.html,
   read 2026-12-16.
7. libadwaita docs, `adw_about_dialog_new_from_appdata`,
   https://gnome.pages.gitlab.gnome.org/libadwaita/doc/main/ctor.AboutDialog.new_from_appdata.html,
   read 2026-12-16.
8. SerenityOS source at 5ed6498235ddb6ef5aef8a80a5f0d3863b70e0e5:
   Userland/Libraries/LibGUI/AboutDialog.{h,cpp}, AboutDialog.gml,
   CommonActions.cpp, Action.h; Userland/Libraries/LibCore/Version.cpp;
   Userland/Applications/Calculator/main.cpp (lines 141-146), via
   raw.githubusercontent.com/SerenityOS/serenity, read 2026-12-16.
9. Qt qtbase v6.10.0: src/widgets/dialogs/qmessagebox.cpp (`about`,
   `aboutQt` and their doc comments); src/gui/kernel/qaction.cpp
   (`QAction::MenuRole` docs), via raw.githubusercontent.com/qt/qtbase,
   read 2026-12-16.

## Not settled

- **macOS menu wiring.** That the "About <App>" item in Xcode's default
  MainMenu sends `orderFrontStandardAboutPanel:` to the application (through
  the responder chain) is common knowledge, and the method's action signature
  fits it. But no Xcode template was on this machine and I read no Apple
  source that states it. The HIG [5] settles the item's place and text only.
- **The macOS layout,** meaning field order, font and the panel's
  modality, has no documentation beyond the key descriptions. The keys above
  are the full documented set in this SDK.
- **libadwaita.** I read "main" (1.11.alpha), not a stable release. I did not
  confirm the exact name and version of the "other apps" method.
