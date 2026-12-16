# How do other toolkits report a prompt dialog's answer and a cancel?

Checked: 2026-12-16, against: Flutter stable (3.50.3) source; libadwaita
docs (main, AdwAlertDialog since 1.5); Windows App SDK docs (WinUI
ContentDialog, page updated 2026-07-28); GTK 4 docs plus `gtkalertdialog.c`
on main (4.25.2 development); Qt 6 docs (doc.qt.io/qt-6, current); Apple
developer docs (SwiftUI, AppKit; JSON form of the pages); SerenityOS
LibGUI source on master (commit 5ed64982, 2026-12-15).

## Answer

Four of the eight toolkits use "a value, or nothing" for cancel. Flutter
returns `Future<T?>`, and a barrier tap or the back button gives `null`.
Qt `getText` returns a null `QString` and sets `*ok = false`. SerenityOS
`FilePicker` returns `Optional<ByteString>`. GTK's `GtkAlertDialog` gives an
error (`GTK_DIALOG_ERROR_DISMISSED`) when no `cancel-button` is set.

The other four map cancel to one of their own answers:
- libadwaita returns `close-response` (default `"close"`).
- WinUI returns `ContentDialogResult::None`.
- SerenityOS returns `ExecResult::Cancel`.
- GTK, with `cancel-button` set, returns that button's index.

Most toolkits mark buttons by role or appearance:
- libadwaita has `SUGGESTED` and `DESTRUCTIVE` appearances.
- SwiftUI has the `.cancel` and `.destructive` roles, plus `.close` and
  `.confirm` from version 26.
- Qt has `RejectRole`/`NoRole`, which picks the Escape button.
- WinUI has `DefaultButton`.

Return goes to the default button, and Escape goes to the cancel or close
button.

## Findings

### (a) Flutter `showDialog<T>`
- Its signature is `Future<T?> showDialog<T>({...})`. The future "resolves to the value (if any) that was passed to [Navigator.pop] when the dialog was closed." [1]
- A barrier tap on a dismissible barrier calls `Navigator.maybePop(context)` and passes no result, unless the route sets `onDismiss`. `maybePop<T>([T? result])` defaults `result` to null, so the future completes with `null`. [2][3]
- The system back button also goes through `maybePop`/`pop` with no result, so it too gives `null`. This is inferred from the same `maybePop` path. I did not read the back-button dispatcher's code (see Not settled).

### (b) libadwaita `AdwAlertDialog` (since 1.5)
- "Each response has a unique string ID, and a button label." [4]
- `adw_alert_dialog_choose_finish` returns `const char*`: "The ID of the response that was selected, or AdwAlertDialog:close-response if the call was cancelled." No error path is documented. [5]
- `close-response` is passed to `::response` "if the dialog is closed by pressing Escape or with a system action". It "doesn't have to correspond to any of the responses in the dialog". "The default close response is `close`." [6]
- `default-response`: "The button corresponding to this response will be set as the default widget of the dialog". It defaults to NULL, and then "the last added response will be focused by default." [7]
- `AdwResponseAppearance` has three values: `ADW_RESPONSE_DEFAULT` (0), `ADW_RESPONSE_SUGGESTED` (1, "important responses such as the affirmative action") and `ADW_RESPONSE_DESTRUCTIVE` (2, "draw attention to the potentially damaging consequences"). [8]
- The docs also say: "Negative responses like Cancel or Close should use the default appearance." [9]

### (c) WinUI `ContentDialog.ShowAsync`
- `ContentDialogResult` has three values: `None = 0` ("No button was tapped."), `Primary = 1` and `Secondary = 2`. [10]
- "If the user presses ESC, the system back arrow, or Gamepad B, the result of this method will be `None`." [11]
- "The dialog's close button is also invoked when the user performs a Cancel action". The docs' sample groups the close button with Escape and back under `None` ("User pressed Cancel, ESC, or the back arrow"). [11]
- `DefaultButton` "will receive the Accent Button visual treatment, respond to the ENTER key automatically, and receive focus". [11]

### (d) GTK 4 `GtkAlertDialog` `choose_finish` (since 4.10)
- It returns `int`: "The index of the button that was clicked, or -1 if the dialog was cancelled and GtkAlertDialog:cancel-button is not set". On error it sets a `GError`. [12]
- `cancel-button` "Determines what happens when the Escape key is pressed". If it holds a valid index, Escape counts as that button. "If it is -1 or not a valid index for the buttons array, then an error is returned." The default is -1. If `buttons` is NULL, the automatic "Close" button is both the cancel and the default button, "so 0 is returned". [13]
- The code: if the user dismisses the dialog and `cancel_return >= 0`, it returns that index. Otherwise it sets the error `GTK_DIALOG_ERROR` / `GTK_DIALOG_ERROR_DISMISSED` ("Dismissed by user"). A close by the application gives `GTK_DIALOG_ERROR_CANCELLED` ("Cancelled by application"). [14]
- `GtkDialogError` has three values: `FAILED` (0), `CANCELLED` (1, "cancelled via its GCancellable") and `DISMISSED` (2, "cancelled by the user (via a Cancel or Close button)"). [15]

### (e) Qt
- `QInputDialog::getText` returns `QString`. "*ok will be set to true if the user pressed OK and to false if the user pressed Cancel". "If the dialog is rejected, a null QString is returned." [16]
- The `QMessageBox` static functions (`question`, `warning`, `information`, `critical`) return the `StandardButton` that was clicked, or the escape button if Esc was pressed. [17]
- `exec()` returns a `StandardButton` for standard buttons. For custom buttons it returns an opaque value; use `clickedButton()` instead. [17]
- `setEscapeButton()` sets the Esc button. Without it, Qt picks one in this order: the only button; a Cancel button; or exactly one Reject/No-role button. If none applies, "pressing Esc has no effect". `clickedButton()` is `nullptr` if Esc was pressed with no escape button. [17]
- Enter activates the default button, set with `setDefaultButton()`. Otherwise Qt picks one by role. [17]

### (f) SwiftUI `Button(role:)`
- `ButtonRole` (iOS 15 / macOS 12) has `.cancel` ("a button that cancels an operation") and `.destructive` ("deletes user data, or performs an irreversible operation"; it shows a destructive appearance). `.close` and `.confirm` were added in version 26 (iOS/macOS 26). [18]
- Alerts: "No default cancel action is provided. If you want to show a cancel action, use a button with a role of cancel." "You can influence the default button by assigning it the defaultAction keyboard shortcut." "The system may reorder the buttons based on their role and prominence." [19]
- Confirmation dialogs: "Dialogs include a standard dismiss action by default. If you provide a button with a role of cancel, that button takes the place of the default dismiss action." [20]
- `KeyboardShortcut.defaultAction` is Return. `KeyboardShortcut.cancelAction` is Escape ("cancelling the in-progress action or dismissing a prompt"). [21]
- The result is not returned: the `isPresented` binding is set to false, and the chosen `Button`'s action closure runs. [19][20]

### (g) AppKit `NSAlert`
- `runModal() -> NSApplication.ModalResponse`. It returns the constant that identifies the button clicked. It "can return values other than those specific to the alert buttons ... if the alert is canceled programatically." [22]
- Buttons are identified by position: `alertFirstButtonReturn` (1000), `alertSecondButtonReturn`, `alertThirdButtonReturn`, then "NSAlertThirdButtonReturn + n". `NSButton.tag` can set a custom return value. [23]
- "By default, the first button has a key equivalent of Return, any button with a title of 'Cancel' has a key equivalent of Escape, and any button with the title 'Don't Save' has a key equivalent of Command-D (but only if it's not the first button)." [23]

### (h) SerenityOS LibGUI
- `Dialog::ExecResult` has six values: `OK = 0`, `Cancel = 1`, `Aborted = 2`, `Yes = 3`, `No = 4` and `Reveal = 5`. `MessageBox::show` returns `ExecResult`; `try_show` returns `ErrorOr<ExecResult>`. [24][25]
- Escape calls `done(ExecResult::Cancel)`, and so does `Dialog::close()`. [26]
- `FilePicker::get_open_filepath(...)` and `get_save_filepath(...)` return `Optional<ByteString>`. [27]

## Sources

1. Flutter `packages/flutter/lib/src/material/dialog.dart` (stable, 3.50.3), lines 1574-1575, 1621, https://raw.githubusercontent.com/flutter/flutter/stable/packages/flutter/lib/src/material/dialog.dart; https://api.flutter.dev/flutter/material/showDialog.html, read 2026-12-16.
2. Flutter `widgets/modal_barrier.dart` (stable), `handleDismiss`, lines 221-231, read 2026-12-16.
3. Flutter `widgets/navigator.dart` (stable), `maybePop`, lines 2749-2750 and 5572, read 2026-12-16.
4. libadwaita AdwAlertDialog, https://gnome.pages.gitlab.gnome.org/libadwaita/doc/main/class.AlertDialog.html, read 2026-12-16.
5. libadwaita `adw_alert_dialog_choose_finish`, …/doc/main/method.AlertDialog.choose_finish.html, read 2026-12-16.
6. libadwaita `AdwAlertDialog:close-response`, …/doc/main/property.AlertDialog.close-response.html, read 2026-12-16.
7. libadwaita `AdwAlertDialog:default-response`, …/doc/main/property.AlertDialog.default-response.html, read 2026-12-16.
8. libadwaita `AdwResponseAppearance`, …/doc/main/enum.ResponseAppearance.html, read 2026-12-16.
9. libadwaita `adw_alert_dialog_set_response_appearance`, …/doc/main/method.AlertDialog.set_response_appearance.html, read 2026-12-16.
10. WinUI ContentDialogResult, https://learn.microsoft.com/en-us/windows/windows-app-sdk/api/winrt/microsoft.ui.xaml.controls.contentdialogresult, read 2026-12-16.
11. WinUI ContentDialog, https://learn.microsoft.com/en-us/windows/windows-app-sdk/api/winrt/microsoft.ui.xaml.controls.contentdialog, read 2026-12-16 (first 100,000 characters).
12. GTK 4 `gtk_alert_dialog_choose_finish`, https://docs.gtk.org/gtk4/method.AlertDialog.choose_finish.html, read 2026-12-16.
13. GTK 4 `GtkAlertDialog:cancel-button`, https://docs.gtk.org/gtk4/property.AlertDialog.cancel-button.html, read 2026-12-16.
14. GTK `gtk/gtkalertdialog.c` (main, 4.25.2), `response_cb`, lines 604-627, https://raw.githubusercontent.com/GNOME/gtk/main/gtk/gtkalertdialog.c, read 2026-12-16.
15. GTK 4 `GtkDialogError`, https://docs.gtk.org/gtk4/error.DialogError.html, read 2026-12-16.
16. Qt 6 QInputDialog, https://doc.qt.io/qt-6/qinputdialog.html, read 2026-12-16.
17. Qt 6 QMessageBox, https://doc.qt.io/qt-6/qmessagebox.html, read 2026-12-16.
18. SwiftUI ButtonRole, plus `cancel`, `destructive`, `close`, `confirm`, https://developer.apple.com/documentation/swiftui/buttonrole (JSON at developer.apple.com/tutorials/data/documentation/…), read 2026-12-16.
19. SwiftUI `alert(_:isPresented:actions:message:)`, https://developer.apple.com/documentation/swiftui/view/alert(_:ispresented:actions:message:), read 2026-12-16.
20. SwiftUI `confirmationDialog(_:isPresented:titleVisibility:actions:)`, https://developer.apple.com/documentation/swiftui/view/confirmationdialog(_:ispresented:titlevisibility:actions:), read 2026-12-16.
21. SwiftUI `KeyboardShortcut.cancelAction` / `.defaultAction`, https://developer.apple.com/documentation/swiftui/keyboardshortcut/cancelaction and …/defaultaction, read 2026-12-16.
22. AppKit `NSAlert.runModal()`, https://developer.apple.com/documentation/appkit/nsalert/runmodal(), read 2026-12-16.
23. AppKit `NSAlert.addButton(withTitle:)`, https://developer.apple.com/documentation/appkit/nsalert/addbutton(withtitle:), read 2026-12-16.
24. SerenityOS `Userland/Libraries/LibGUI/Dialog.h` (master 5ed64982), `enum class ExecResult`, lines 18-25, read 2026-12-16.
25. SerenityOS `Userland/Libraries/LibGUI/MessageBox.h` (master), read 2026-12-16.
26. SerenityOS `Userland/Libraries/LibGUI/Dialog.cpp` (master), lines 63-80, read 2026-12-16.
27. SerenityOS `Userland/Libraries/LibGUI/FilePicker.h` (master), lines 40-41, read 2026-12-16.

## Not settled

- **SwiftUI keys.** Apple's docs do not say that a `.cancel`-role button in an alert or confirmation dialog gets Escape automatically. They document Escape only as `KeyboardShortcut.cancelAction`. They also do not say that a `.destructive` button never becomes the default.
- **Flutter back button.** I did not trace the Android back button's path to `maybePop` in the code. The `null` result comes from `maybePop`'s default argument.
- **WinUI.** The docs do not state the result of a direct click on the close button or of `Hide()`. The sample implies `None` for the close button.
- **libadwaita.** The docs do not say directly that Return activates `default-response`. They say only that it becomes the dialog's default widget.
- **Versions.** The GTK code was read on main (4.25.2), not on a stable tag. Its docs and code agree.
