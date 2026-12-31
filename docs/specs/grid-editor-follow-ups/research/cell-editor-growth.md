# How do Excel, LibreOffice Calc and Google Sheets grow the in-cell editor as its text outgrows the cell?

Checked: 2026-12-30, against LibreOffice core master at commit
9c0cadd5cd2ce4363888923b622985640b1e5b18 (2026-12-30), Qt qtbase dev at
commit b565ec8dff7fcf5fa565b17e53e77d2dd59e7345 (2026-12-30), and
Microsoft's Excel "Edit cell contents" support page (read 2026-12-30).
Excel and Google Sheets are closed source, and neither vendor's
documentation describes this.

## Answer

Only LibreOffice Calc and Qt are settled, from their source code.
**LibreOffice Calc** grows the editor in whole columns, and only as far as
the text needs. The direction follows the cell's alignment attribute.
A cell explicitly aligned right grows to the left and keeps its text
right-aligned. A number with default ("Standard") alignment starts
right-aligned, but grows to the right, and its text switches to
left-aligned once the editor grows. Centered text grows both ways.
Growth stops at the last visible column of the pane. Past that, the text
wraps at the edge of the pane's grid window and the editor grows down in
whole rows, up to the last visible row. After that the text scrolls.
**Qt's QExpandingLineEdit** grows to the text's pixel width (not whole
columns), always to the right in left-to-right layout whatever the text's
alignment. It stops at the right edge of its parent viewport and then
scrolls on one line. Its frame, if it has one, is drawn around the whole
grown widget.
**Excel and Google Sheets:** no primary source covers (a) to (e). Only
someone watching the products could settle them.

## Findings

### LibreOffice Calc (sc/source/ui/view/viewdata.cxx, sc/source/ui/app/inputhdl.cxx)

- **The direction comes from the cell's horizontal-justify attribute,
  not from the text.** `EditGrowX` and `SetEditEngine` set
  `bGrowCentered = (eJust == Center)` and
  `bGrowToLeft = (eJust == Right)`. A Standard-aligned cell grows to the
  left only when its edit adjust is Right and that adjust is *not* for a
  number (RTL text, tdf#144296). The code comment reads: "numbers
  (existing or started) with default alignment extend to the right." [1]
- **A Standard-aligned number cell starts right-adjusted.** `ScInputHandler`
  sets `eSvxAdjust = SvxAdjust::Right; bAdjustForNumber = true` when the
  cell holds a value. [2]
- **When the editor grows, the text's alignment is reset to match the
  growth.** After a rightward grow, `EditGrowX` runs
  `SetDefaultItem(SvxAdjustItem(SvxAdjust::Left, …))` ("switch to
  left-aligned"). After a leftward grow it sets Right, and after a
  centered grow it sets Center. So a default-aligned number turns
  left-aligned while it grows to the right, and an explicitly
  right-aligned cell stays right-aligned while it grows to the left. [1]
- **It grows in whole columns, only while the text is wider than the
  area.** Each loop is `while (aArea.GetWidth() < nTextWidth && …)` and
  adds `GetColWidth` of the next column (`++nEditEndCol` or
  `--nEditStartCol`). [1]
- **Horizontal growth stops at the visible columns.** The limits are
  `nLeft = GetPosX(eHWhich)` and `nRight = nLeft + VisibleCellsX(eHWhich)`,
  the first and last visible columns of the active pane. The area is
  also clamped to the editor's paper width. [1]
- **Past the edge the text wraps and the editor grows down.** For a cell
  that doesn't wrap, the paper width is the space from the cell's left
  edge to the grid window's right edge (`nGridWidthPx - aPixRect.Left()`).
  For a right-grower it is the space from the window's left edge to the
  cell's right edge (`aPixRect.Right()`). For a wrapping cell it is the
  cell's own width. EditEngine breaks lines at the paper width, and
  `EditGrowY` then adds whole rows (`++nEditEndRow`) while the text is
  taller than the area, up to the last visible row
  (`GetPosY + VisibleCellsY`) or the paper height. A formula gets a
  larger allowance before its first extra row. [1]
- **Once the bottom is reached, the text scrolls.** `EditGrowY` sets
  `EVControlBits::AUTOSCROLL` when `nEditEndRow >= nBottom` or the paper
  height is reached, and stops growing. [1]
- **An editor that starts off the right of the window keeps the cell's
  width** (`nSizeXPix <= 0` → `aPixRect.GetWidth()`). [1]
- **The cell's outline:** the growth code sets the EditView's output area
  and repaints it. It draws no outline, and this code doesn't show
  whether the cell cursor outline follows the grown area. [1]

### Qt QExpandingLineEdit (src/widgets/itemviews/qitemeditorfactory.cpp)

- **It resizes on every text change to the text's pixel width:**
  `hintWidth = minimumWidth() + fontMetrics().horizontalAdvance(displayText())`. [3]
- **The width is bounded by the parent.** `newWidth = qBound(qMin(originalWidth, maxWidth), hintWidth, maxWidth)`
  never shrinks below the cell's original width. `maxWidth` is
  `parentWidth - x` in left-to-right layout, so the editor stops at the
  viewport's right edge. In right-to-left layout `maxWidth` is `x + oldWidth`
  and the widget is moved left, so it grows to the left. The
  direction comes from the widget's layout direction (`isRightToLeft()`),
  not from the text's alignment. [3]
- **Past the edge, a QLineEdit stays on one line and scrolls its text
  horizontally.** That is standard QLineEdit behavior. The
  growth code never changes the editor's height. [3]
- **Its frame follows the style hint `SH_ItemView_DrawDelegateFrame`,**
  so a frame, when drawn, surrounds the whole grown editor. [3]
- **Only text gets an expanding editor.** The default factory uses it for
  QString and unknown types only. Integers and doubles get frameless spin
  boxes, which don't grow. [3]

### Microsoft Excel (desktop)

- **The official documentation is silent on growth.** "Edit cell
  contents" says only that Edit mode can't change wrapping or alignment,
  that the arrow keys move inside the cell, and that "Edit" shows in the
  status bar. [4]

### Google Sheets

- **No vendor documentation found.** A search turned up only forum and
  bug reports about row height after editing, which don't settle
  (a) to (e).

## Sources

1. LibreOffice core, `sc/source/ui/view/viewdata.cxx` (`ScViewData::SetEditEngine`, `EditGrowX`, `EditGrowY`), master at 9c0cadd5cd2c, https://raw.githubusercontent.com/LibreOffice/core/master/sc/source/ui/view/viewdata.cxx, read 2026-12-30.
2. LibreOffice core, `sc/source/ui/app/inputhdl.cxx` (edit adjust choice before `SetEditAdjust`/`SetEditAdjustIsForNumber`), master at 9c0cadd5cd2c, https://raw.githubusercontent.com/LibreOffice/core/master/sc/source/ui/app/inputhdl.cxx, read 2026-12-30.
3. Qt qtbase, `src/widgets/itemviews/qitemeditorfactory.cpp` (`QExpandingLineEdit::resizeToContents`, `QDefaultItemEditorFactory::createEditor`), dev at b565ec8dff7f, https://raw.githubusercontent.com/qt/qtbase/dev/src/widgets/itemviews/qitemeditorfactory.cpp, read 2026-12-30.
4. Microsoft Support, "Edit cell contents" (Excel), https://support.microsoft.com/en-us/excel/edit-cell-contents, read 2026-12-30.

## Not settled

- **Excel desktop and Google Sheets, (a) to (e):** neither vendor
  documents how the editor grows, and their code is closed. Only someone
  watching the products can settle this, so a check against the running
  products would be needed. The web sources found were forum posts, and
  none answered these questions.
- **LibreOffice, (e):** the code read doesn't show whether the cell
  cursor outline is redrawn around the grown area or stays on the cell.
- **LibreOffice's sources are from master, not a released version.** No
  version is pinned, so master is the reference, and the growth code
  carries bug numbers back to tdf#65563 and tdf#144296.
