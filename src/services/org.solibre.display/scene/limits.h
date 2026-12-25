// The limits of the scene: every number the spec's Limits and Scene nodes
// tables name, in one place for the rules, the parsers and their tests. Pure.
#ifndef SOLIBRE_DISPLAY_SCENE_LIMITS_H_
#define SOLIBRE_DISPLAY_SCENE_LIMITS_H_

#include <cstddef>
#include <cstdint>

namespace solibre::display::scene {

/// Windows of one app connection.
inline constexpr std::size_t kMaxWindows = 256;
/// A window's smallest side, in logical units.
inline constexpr int kMinWindowSide = 64;
/// A window's side in device pixels.
inline constexpr int kMaxDevicePixels = 8192;
/// The device pixels of all of one connection's windows: 64 Mi.
inline constexpr std::int64_t kMaxTotalDevicePixels =
    std::int64_t{64} * 1024 * 1024;
/// Nodes in one window, the pending ones counted.
inline constexpr std::size_t kMaxNodes = 4096;
/// Levels below the root.
inline constexpr int kMaxDepth = 32;
/// Changes before a `commit`.
inline constexpr std::size_t kMaxChanges = 4096;
/// A `text` node's text, which the schema's `text` field agrees with.
inline constexpr std::size_t kMaxTextBytes = 4096;
/// Text bytes in one window's committed tree: 256 KiB.
inline constexpr std::size_t kMaxWindowTextBytes = std::size_t{256} * 1024;
/// Text areas in one window (text-editor R4's Limits). A text area's text has
/// no limit but memory, and counts in none of the window's text.
inline constexpr std::size_t kMaxTextAreas = 4;
/// The edits of one text area that a worker keeps between other kept messages
/// for an app that can't take them: this many, or this many bytes of inserted
/// text, and then one `area-edited` covers the run (R9).
inline constexpr std::size_t kMaxPendingAreaEdits = 256;
inline constexpr std::size_t kMaxPendingAreaEditBytes = std::size_t{64} * 1024;
/// The most bytes of an `area-edited`'s inserted text that go inline; more go
/// in a memfd.
inline constexpr std::size_t kMaxAreaEditInlineBytes = 8192;
/// A text area's or a field's undo steps (R8, R44).
inline constexpr std::size_t kMaxUndoSteps = 100;
/// Grids in one window (spreadsheet Limits).
inline constexpr std::size_t kMaxGrids = 1;
/// A grid's rows and columns (spreadsheet Toolkit API).
inline constexpr std::uint32_t kMaxGridRows = 1000000;
inline constexpr std::uint32_t kMaxGridColumns = 1024;
/// A grid cell's shown text, in bytes. A grid's texts have no limit but
/// memory, and count in none of the window's text.
inline constexpr std::size_t kMaxCellTextBytes = 256;
/// The cells, and the bytes of their shown texts, of one `set-cells`.
inline constexpr std::size_t kMaxCellsPerSet = 256;
inline constexpr std::size_t kMaxCellSetTextBytes = 8192;
/// A grid's pending or open edit's text, and an `open-edit`'s, in bytes.
inline constexpr std::size_t kMaxGridEditBytes = 1024;
/// The events of all of one app's grids that a worker keeps for an app that
/// can't take them (spreadsheet R34), the coalesced ones counted once.
inline constexpr std::size_t kMaxKeptGridEvents = 4096;
/// The `open`s kept for an app that can't take them (R15).
inline constexpr std::size_t kMaxKeptOpens = 8;
/// The `area-caret`s kept for an app that can't take them, one per text area
/// of its windows (toolkit-polish R44): the oldest goes when more are kept.
inline constexpr std::size_t kMaxKeptCarets = kMaxWindows * kMaxTextAreas;
/// The longest path an `open-document` and an `open` hold, in bytes (R14).
inline constexpr std::size_t kMaxOpenPathBytes = 4095;
/// Transitions and running animations of one window.
inline constexpr std::size_t kMaxMotions = 256;
/// A list's rows, and the highest row a child can hold below them.
inline constexpr std::uint32_t kMaxRows = 1000000;
/// A surface's rows are its width in bytes up to this much more apart.
inline constexpr std::uint32_t kMaxStridePadding = 256;
inline constexpr std::uint32_t kBytesPerPixel = 4;
/// A surface's side, in pixels.
inline constexpr std::uint32_t kMaxSurfaceSide = 2048;

/// An offset in units: from the negative of this to this (Scene nodes).
inline constexpr double kMaxOffsetUnits = 8192.0;
/// An offset as a share of the parent's box: from the negative of this to this.
inline constexpr double kMaxOffsetPercent = 100.0;
/// A spacing in units, from 0 (Layout properties).
inline constexpr double kMaxSpacing = 1000.0;
/// A duration in milliseconds, from 0 (Tokens).
inline constexpr double kMaxDurationMs = 10000.0;
/// An opacity, from 0.
inline constexpr double kMaxOpacity = 255.0;
/// An app's further menus, and the items one menu holds (R22, R49).
inline constexpr std::size_t kMaxMenus = 8;
inline constexpr std::size_t kMaxMenuItems = 32;
/// A menu's or an item's title, in bytes of display text.
inline constexpr std::size_t kMaxMenuTitleBytes = 64;
/// A shortcut's text, such as `Super+Shift+K`, with room to spare.
inline constexpr std::size_t kMaxShortcutBytes = 16;
/// An item's id, from 1: 0 is a separator's.
inline constexpr std::uint32_t kMaxItemId = 2147483647;
/// The picked items one app's kept messages hold (R28).
inline constexpr std::size_t kMaxKeptPicked = 32;
/// A desktop window's smallest side, in logical units: the bar's, the dock's
/// and a menu's. A normal window's is `kMinWindowSide`.
inline constexpr int kMinDesktopWindowSide = 1;
/// Descriptors one app watches (toolkit-parts Limits).
inline constexpr std::size_t kMaxWatches = 64;
/// A tab view's tabs, and a tab's title in bytes of display text (R70).
inline constexpr std::size_t kMaxTabs = 16;
inline constexpr std::size_t kMaxTabTitleBytes = 32;
/// A tooltip's text, in bytes of display text (toolkit-showcase R47).
inline constexpr std::size_t kMaxTooltipBytes = 255;
/// A sidebar list's rows, a row's keywords and a keyword's bytes (R1).
inline constexpr std::size_t kMaxSidebarRows = 512;
inline constexpr std::size_t kMaxSidebarKeywords = 16;
inline constexpr std::size_t kMaxSidebarKeywordBytes = 64;
/// A radio group's options (R23).
inline constexpr std::size_t kMinRadioOptions = 2;
inline constexpr std::size_t kMaxRadioOptions = 16;
/// A page stack's pages (R16).
inline constexpr std::size_t kMaxPages = 64;
/// A divider's widths and a sidebar's thresholds, in units (R9, R21).
inline constexpr int kMaxDividerUnits = 4096;
/// An undo step's name, in bytes of display text (R50), and the most a stack's
/// set limit may be (R45).
inline constexpr std::size_t kMaxUndoNameBytes = 59;
inline constexpr std::size_t kMaxUndoLimit = 1000;
/// The `text-step` reports a worker keeps for an app that can't take them
/// (R51): past it the field's history is cleared.
inline constexpr std::size_t kMaxKeptTextSteps = 4096;
/// The longest text a value is parsed from: the schema's longest string for a
/// property value.
inline constexpr unsigned kMaxValueBytes = 64;

}  // namespace solibre::display::scene

#endif  // SOLIBRE_DISPLAY_SCENE_LIMITS_H_
