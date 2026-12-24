# Reference

Namespace `solibre::toolkit`. `make docs` builds the complete API pages, with
every declaration, from the public headers into
`build/docs/org.solibre.toolkit/html/`; this page says what each class is for.
Include `<solibre/toolkit/toolkit.h>` for all of them.

## Classes

| Class | Calls |
| --- | --- |
| `Application` | `Connect()` (returns once the first `environment` has come); `Run()` (not ended by the last window closing); `LastFailure()`; `Quit(code)`; `OnQuit(→ bool)`; `OnReopen`; `OnSettings`; `Scale()`; `ScreenSize()`; `BundleFolder()`; `StartedToOpen()` (the latest `environment`'s `opening`: an `open` waited for this start); `OnOpen(path)` (the documents the display asks the app to open, the up to 8 that came before it was set given at once, a ninth dropped); `OpenDocument(path)` (asks the display to open a document, `kPathInvalid` for a path that is empty, not absolute or over 4,095 bytes); `OnEnvironment`; `CurrentVariant()` (the variant the screen is in, from the latest `variant` or the variant last asked for by a successful `SetVariant`: `Variant::kLight` before any and on a connection without the theme right); `OnVariant(handler(variant))` (each `variant`); `SetVariant(variant)` (sends `set-variant` with the turn's changes; `kNotPermitted` when the latest `environment`'s `theme` is false, `kNotConnected` before `Connect`; `kTooManyChanges` when the turn's changes have no room; nothing is sent then); `AddMenu(title) → Menu`; `Post(function)`; `After(delay, function)`; `Watch(descriptor, handler)` (an `OwnedFd`, or a plain `int` that something else owns and closes after the watch ends, ADR 0028); `CreateWindow(title, size, minimum, resizable)` |
| `Variant` (`types.h`) | an enum: `Variant::kLight` and `Variant::kDark`; `Environment::theme` says whether the connection holds the theme right |
| `Window` | `SetContent`; `SetTitle(title)`; `Raise()` (raises the window above the app's other windows and focuses it); `Close`; `OnClose(→ bool)`; `OnResized(size)`; `OnKey(key)` (each key the desktop does not take, while the window has keyboard focus); `OnFocused(focused)`; `ClearFocus()` (takes the focus from the window's focused field, if any, and spends the first focus a gain would give) |
| `Widget` (every widget) | `SetPosition`, `SetWidth`, `SetHeight`, `SetMinSize`, `SetMaxSize`, `SetGrow`, `SetShrink`, `SetAlignSelf`; `SetOpacity`; `SetOffset`; `SetTransition`; `Animate`; `StopAnimation`; `SetLabel` |
| `Column`, `Row`, `Box` (`Container`) | `Add`, `Insert`, `Remove`, `Clear`; `SetGap`, `SetPadding`, `SetJustify`, `SetAlign`; `SetFill`, `SetBorder`, `SetRadius`, `SetClip` |
| `Label` | `SetText`, `SetFont`, `SetColour`, `SetAlign`, `SetWrap`, `SetMaxLines`, `SetOverflow` |
| `Button` | made with its text; `SetText`, `SetEnabled`; `OnClicked(handler)` or `OnClicked(handler(Click))`, which is given the click count (1 for a click, 2 for the second of a double click, up to 255; each click is delivered at once) and the held `Modifiers`, the handler set last being the one that runs; `OnHovered(inside)`; `SetFill`, `SetRadius`, `SetPadding`; `SetContent(widget)` (replaces the text, which `SetText` brings back; a control anywhere in it gives `kControlUnderButton`) |
| `TextField` | `Text`, `SetText`, `SetPlaceholder`, `SetMaxLength`, `SetEnabled`; `OnEdited(text) → optional text`; `OnSubmitted`; `Focus()` (asks for the keyboard focus at the next commit: at once while the window has keyboard focus, else when it gains it, in place of the first field; a disabled field or one removed first takes none); `SetFirstFocus(false)` (keeps the field out of the first focus a window gives, as Tab and a press still reach it); `OnFocusChanged(handler(focused))` and `HasFocus()` (the worker's `field-focus`, the handler called only when the value changes) |
| `Switch` | made with its text; `SetText`, `SetOn(on)`, `IsOn()`, `SetEnabled`; `OnFlipped(handler(on))`, called only when a flip changes what `IsOn()` gave, `IsOn()` already the new state. Its look is a row of the text and the 40 by 24 unit switch node, whose role is `switch` and whose label is the text; a `Switch` under a button gives `kControlUnderButton` |
| `TextArea` | made with the `Application`; `SetText(text) → AreaText` (checks the text once, `kTextInvalid` for bytes that are not text, `kNoMemory` for text it cannot hold; sent as one `set-area-text`, the newest only, never before the last is answered); `Text() → AreaText` (the toolkit's copy, which follows each edit the worker made); `SetFont`, `SetColour`, `SetEnabled`, `SetPadding`; `OnEdited(start, end, inserted)` (once for each edit, `Text()` already following it); `OnRefused(reason)` (`kStale` or `kNoMemory`, `Text()` left as it was) |
| `AreaText` | a text area's text, read only: `Size()`; `ForEachChunk(visit)` (the views live as long as any handle to the text); `Copy(begin, end) → string` (`kOutOfRange`, `kNoMemory`); `==`. Copying a handle costs nothing |
| `Grid` | made with the `Application`, 1 row by 1 column until `SetSize(rows, columns)` (1 to 1,000,000 and 1 to 1,024, `kOutOfRange` outside them; a smaller size drops the cells past it and moves a selection past it); `SetCell(row, column, shown, kind)` with `CellKind` `kStart`, `kEnd` or `kNumber` (`kOutOfRange` outside the grid, `kTooLong` over 256 bytes, `kTextInvalid` for bytes that are not UTF-8 or a `kNumber` text that is not a finite number, `kNoMemory`; sent whether the text differs or not, a turn's cells as one group of `set-cells`, at most 256 cells and 8,192 bytes a set, one group unanswered at a time); `Select(row, column)`; `Selected()`, the cell of the latest event given to the app or of its own `Select`; `SetFormulaBar(field)`; `OpenEdit(row, column, field, text)` (text cut at 1,024 bytes); `EndEdit()`; `SetEnabled`; handlers each given the event's `Cell` first: `OnSelected`, `OnStartEdit(in_bar)`, `OnPending(text)`, `OnDropped`, `OnOpened(in_bar)`, `OnCommit(GridCommit {text, after_input})`, `OnCancel`, `OnClear`; `OnRefused(error)` (`kNoMemory`, the cells sent again with the next group, not at once); `OnHeld()` (the worker holds a group of the cells, whole). A window holds one `Grid`: a second `Add` gives `kLimit` and places nothing. Its role is `grid` |
| `ScrollView` | `SetContent` |
| `List` | `SetRowCount`, `SetRowHeight`, `SetRowBuilder(row → widget)`; `OnRowDropped(row)` (a row's widget is about to be destroyed: the worker stops wanting it, a smaller count takes it, or the list could not place it; not for the list's own destruction); `ScrollTo(row)` (scrolls the list the least that shows the row, at the next commit; `kOutOfRange` for a row at or past the count) |
| `ProgressBar` | an indeterminate bar animated by the scene worker |
| `Menu` | `AddItem(title, shortcut) → MenuItem`, `AddSeparator`, `SetTitle`, `Remove` (this menu alone) |
| `MenuItem` | `SetTitle`, `SetEnabled`, `SetShortcut`, `OnPicked` |
| `Image` | `SetPixels(pixels, width, height, alpha)`; `SetIcon(folder, name, size)`; `SetStockIcon(icon, size)` (`stock_icon.h`) |
| `StockIcon` (`stock_icon.h`) | the kind icons of the icon theme: `kFolder`, `kDocument`, `kText`, `kImage`, `kPdf`, `kAudio`, `kVideo`, `kArchive`, `kTrash`; `Image::SetStockIcon(icon, size)` shows one, 1 to 48 units across, again at each change of scale, with `SetIcon`'s errors, `kIconUnreadable` also when neither the theme nor the default theme has it |
| `Desktop` (`desktop.h`, the desktop's own) | made from a connected `Application`; `OnFoundApp`, `OnAppState`, `OnFocusedApp`, each first given what came before it was set, and `OnDismiss`; `Activate`, `QuitApp`, `OpenSettings`, `ShowAbout(app)`, `Pick`; `RaiseWindow(window)`; `CreateWindow(kind, at, size)` (the `bar` or the `dock`); `CreateMenuWindow(anchor, menu)` (a `PopUpMenu`'s `Core()`); every call gives `kNotDesktop` on another app's connection |
| `PromptDialog`, `MessageDialog` (`dialog.h`; both a `Dialog`) | `PromptDialog::Show(application, owner, title, text, buttons, cancel)` (one to three buttons of 1 to 64 bytes, `cancel` the index Escape and the close button answer with; the window is 420 by 160 and not resizable; `kOutOfRange` for any other argument, `kNotConnected` before `Connect`, or the display's refusal, with nothing shown); `OnAnswered(index)` (Return answers with the last button); `MessageDialog::Show(application, owner, title, text, button)`; `OnDismissed`; `Dialog::Close()` (unanswered, at the end of the turn), `Dialog::Raise()`. A dialog closes unanswered when its owner closes |
| `Document`, `DocumentOptions`, `DocumentController` (`document.h`) | an app subclasses `Document` (`Read(FileBytes)`, `Show(title) → Window`, `Write() → TextChunks`, `Saved()`, `Settle(done)`, and `CanUndo`, `CanRedo`, `Undo`, `Redo`) and calls `Refused`; `Document(application, memory)` makes its `UndoStack()`, which `CanUndo`, `CanRedo`, `Undo` and `Redo` default to and whose clean mark is its edited state; `DocumentController(application, files, choosers, make, options)` with `Start()` adds the `File` menu (New, Open…, Close Window, Save, Save As…), an `Edit` menu of Undo and Redo when `DocumentOptions::edit_menu` is set, and asks to save changes before a window closes or the app quits |
| `Window::UndoStack()`, `SetUndoStack(stack)`, `WindowOptions` | the window's undo stack, made on first use: the fields and text areas of the window join it; `SetUndoStack` shares another window's or a document's. `WindowOptions {buttons, resizable, minimum}` is the third argument of `Application::CreateWindow(title, size, options)`: `buttons` says which title-bar buttons it has (close by default; minimize and zoom are named, and draw nothing until the OS supports them), `resizable` whether the user may resize it, `minimum` its least size (64 up to its size) |
| `Application::CreatePanelWindow(owner, title, size, options)` | a window floating above its own app's windows while the app is the focused app, and hidden while it is in the background; it closes with its owner, and Escape or its close button closes it. Meant for inspectors, tool palettes and a font panel window |
| `UndoStack` (`undo_stack.h`) | `Register(name, reversal, merge_id)` (a callable giving `UndoResult::kChanged` or `kNothing`; `kNoMemory` is said before the app changes anything); `BeginGroup`, `EndGroup`, `Pause`, `Resume`; `SetLimit`; `Undo`, `Redo`; `RemoveAll`; `SetClean`, `IsClean`; `CanUndo`, `CanRedo`, `UndoName`, `RedoName`; `OnChanged`; `AddMenuItems(application, menu)` adds the ready-made `Undo` and `Redo` items, acting on the stack of the window that last had keyboard focus. `Application::UndoStack()` is the app's own |
| `TabView` | `AddTab(title, content)` (1 to 16 tabs, titles 1 to 32 bytes), `SetSelected(index)`, `Selected()`, `OnSelected(handler)` |
| `Toolbar`, `StatusBar` | `Toolbar`: `Add`, `Insert`, `Remove`, `Clear`, `SetEdgeLine(on)`. `StatusBar(application)`: `SetText`, `ShowMessage(text, duration)` (a message over the text for a while), `ClearMessage`, `SetEdgeLine` |
| `BreadcrumbBar`, `SearchField`, `Separator` | `BreadcrumbBar`: `SetSegments(texts)`, `SetMostShown(most)` (the middle segments are elided), `OnSegment(index)`. `SearchField`: a text field with a clear button; `Text`, `SetText`, `SetPlaceholder`, `OnEdited`, `OnSubmitted`, `OnEscape`, `Focus`. `Separator(orientation)`: a line, `SetColor`, `SetInsets` |
| `PopUpMenu<T>` (`pop_up_menu.h`) | `AddItem(title, shortcut, value)`, `AddSeparator`, `SetEnabled(index, enabled)`, `Show(anchor)` or `Show(window, point)`; `OnAnswer(handler(optional<T>))`: the picked item's value, or none when the menu closed without a pick. One is open per app, with at most 32 items |
| `AppIcon`, `IconTile` (`app_icon.h`) | `AppIcon(application, bundle, icon, size)`, 16 to 256 units (48 by default); `IconTile(application, bundle, icon, name, size)`: the dock's tile, `SetFill`, `OnClicked`; the name is its accessible label |
| `Link` | `Link(text, url)`: a button drawn as a link; `SetText`, `SetUrl`, `SetEnabled`, `OnClicked`, `SetTracksVisited`, `SetVisited` |
| `Modifiers`, `Modifier` (`modifiers.h`) | the modifier keys held at a key press or a click: `Has(modifier)`, `With`, `None()`; `Key::modifiers` and `Click::modifiers`, given to `Button::OnClicked(handler(Click))` |
| `DialogHandle` | `Dialog::Handle()`: `Raise()`, `Close()`, `IsOpen()` on a dialog that may have closed already |
| `MemoryPort`, `HeapMemory()`, `OwnedFd` (`memory.h`, `owned_fd.h`) | the port that says when memory can't be given, and the small containers over it; an owned file descriptor, closed in its destructor |
| `AboutOptions`, `Application::OnAbout`, `ShowAbout()` | the About window an app gets from its manifest's values; `SetAboutOptions` sets values in their place |
| `RunApplication`, `Say`, `SayOnStandardError` (`run.h`) | what every app's `main` does: `RunApplication(application, name, start, say)` connects (one connected already runs as it is), calls `start`, which makes the app's first windows and gives whether it did, and runs the loop; each failure is a line to `say` (`<name>: cannot connect to the display`, `<name>: cannot make the window`, `<name>: <cause>`), and the status is what `Run` gave or 1; `SayOnStandardError` says a line on the standard error stream |
| `ShowDocumentWindow` (`document.h`) | makes a document's window: `ShowDocumentWindow(application, title, size, minimum, build)` makes the window, calls `build(window)` to fill it, and closes the window and gives the error when `build` fails |
| `DocumentFiles`, `SystemDocumentFiles` (`document_files.h`), `IsText` | the files a document layer reads and writes: `Read(path)`, `Save(path, chunks, replace)` (a new file is made beside the target and renamed over it, `kReplace` keeps the mode), `Exists(folder, name)`; `SystemDocumentFiles(most_bytes)` is the one over the system; `IsText(bytes)` says whether bytes are UTF-8 text with no NUL |
| `SidebarList<T>` (`sidebar_list.h`) | rows of an optional `RowIcon` (`RowIcon::Stock(icon)` or `RowIcon::Bundle(name)`), a title and the app's value `T`, which `==` compares: `SetRows(entries)` (a `SidebarHeader {title}` or a `SidebarRow<T> {title, icon, value, keywords, children}`; at most 512 rows; `kOutOfRange` for any other, changing nothing; the row of the value that was selected stays selected); `SetSelected(value)`, `Selected()`, `OnSelected(handler(value))` (a click on a selected row calls it again); `SetExpanded(value, expanded)`; `SetParentClick(ParentClick)` (`kShowsPage` or `kOnlyExpands`); `SetSearchText(text)` and `FirstMatching()`. The list is one Tab stop, with the focus ring on its selected row; Up, Down, Home, End, Left and Right move among its rows while it has focus. A row whose icon cannot be read keeps the icon's place, empty (`kIconUnreadable`) |
| `SplitView` | `SetSidebar(widget)`, `SetContent(widget)`, `SetSidebarWidth(width)`, `SidebarWidth()`, `SetSidebarLimits(least, most)`, `OnSidebarWidth(handler(width))` (the scene worker moves the divider as the pointer drags it), `SetCollapsed(bool)`, `SetContentBar(...)`; `kNotPermitted` for `SetSidebar`, `SetContent` and `SetCollapsed` while a stack sidebar is attached |
| `PageStack` | `AddPage(content)`, `SetShown(index)`, `Shown()`, `Size()`, `OnShown(handler(index))`: every page but the shown one is hidden |
| `StackSidebar`, `SidebarPage`, `SidebarSection`, `SidebarMode` (`stack_sidebar.h`) | `StackSidebar::Attach(application, split, stack)` puts it in the split view's sidebar pane over the page stack; `SetPage(index, SidebarPage {title, icon, header, keywords, children})`, `AddFooterPage(index)`, `AddFooterAction(title, icon, handler)`, `SetSearch(bool)`, `SetParentClick`, `SetMode(SidebarMode::Full() / Compact() / Hidden() / Auto(narrow, wide))` (`Narrow()` and `Wide()` give `std::optional<int>`, set for auto only), `Mode()`, `OnModeChanged(handler(mode))`. Full shows the list; compact a 48-unit strip of the icons; hidden collapses the pane behind a menu button; auto follows the split view's width, the strip between the thresholds, where the menu button opens the list as an overlay |
| `Checkbox`, `CheckState` | `Checkbox(text)`, `SetText`, `SetState(kOff / kOn / kMixed)`, `State()`, `SetEnabled`, `OnToggled(handler(state))`: the worker flips it at once, mixed to on |
| `RadioGroup` | `RadioGroup::Make(texts)` (2 to 16 options), `SetSelected(index)`, `Selected()`, `SetEnabled`, `OnSelected(handler(index))`; the group is one Tab stop, Down and Right selecting the next option |
| `Select<T>` | `AddOption(title, value)`, `AddSeparator()`, `SetEnabled(index, enabled)`, `SetSelected(value)`, `Selected()`, `SetEnabled(bool)`, `OnChanged(handler(value))`; a click opens its pop-up beside it, Up and Down on a closed select select the previous and next option |
| `Widget::SetTooltip(text)`, `Tooltip()` | a tooltip of 1 to 255 bytes of display text on any widget; none removes it; the scene worker shows it after the pointer rests 500 ms, inside the window, also while the app is busy; it is also the widget's accessible description |
| `ScrollView::ScrollTo(widget)` | scrolls the view the least that shows `widget`, at the next commit |
| `PopUpMenu<T>::SetChecked(index, checked)` | an item shown with a check mark in a 16-unit column |
| `FileChoosers`, `FileChooser`, `ChooserAnswers` (`file_chooser.h`) | what an app gives the document layer to show its Save and Open windows; abstract, with no code behind it |

`Column` and `Row` are boxes of direction `column` and `row`; `Box` places its
children by their `x` and `y`. Widgets are owned by their parent through
`std::unique_ptr`, and the concrete widgets are final.

## Errors

Every setter and `Add` gives `std::expected<T, Error>`. A call that gives an
`Error` has changed nothing and sent nothing. The values name the rule broken:
`kNotConnected`, `kAlreadyConnected`, `kTooManyChanges`, `kTooManyWindows`,
`kWindowTooWide`, `kTooManyDevicePixels`, `kMinimumOutOfRange`,
`kTooManyNodes`, `kTooDeep`, `kParentHoldsNothing`, `kControlUnderButton`,
`kScrollHoldsOne`, `kRowOutOfRange`, `kRowHeld`,
`kBeforeNotAChild`, `kBeforeUnderList`, `kMaximumBelowMinimum`,
`kFieldTextTooLong`, `kTextTooLong`, `kWindowTextTooLong`, `kTooManyMotions`,
the menus' `kTooManyMenus` and `kMenuTitleInvalid`, `Image::SetIcon`'s and `Image::SetStockIcon`'s
`kIconUnreadable`, a text area's `kTextInvalid`, `kNoMemory` and `kTooManyTextAreas`, a grid's `kTooLong` and `kLimit`, `kPathInvalid` for a document path, `kNotPermitted` for `SetVariant` without the theme right, the `Desktop`'s `kNotDesktop`, `kAnchorNotInBar` and
`kTooManyDesktopWindows`, and the rest of `error.h`.

## Limits

| Limit | Value |
| --- | --- |
| Windows per app connection | 256, and the 64 Mi device pixels of all its windows (`kTooManyDevicePixels`) |
| Further menus; items in a menu | 8; 32 |
| Widgets in a window | 4,096; nested at most 32 deep |
| Changes before one commit | 4,096 |
| Text in one widget | 4,096 bytes; 256 KiB in a window |
| A field's text | 1,024 bytes and its maximum length in code points |
| Text areas | 4 per window; each holds a text as large as memory allows, not counted in a window's 256 KiB of text |
| List rows | 0 to 1,000,000, each 1 to 1,024 units high |
| Transitions and running animations in a window | 256 |
| A widget's size and position | 0 to 8,192 units |

## Threads

Every call but `Application::Post` is made on the thread that calls `Run`, and
callbacks run there.
