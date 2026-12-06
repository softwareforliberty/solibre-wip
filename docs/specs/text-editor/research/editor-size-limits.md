# What are the largest files macOS TextEdit and Windows Notepad (Windows 11 and historical) will open, how do they behave near that size, and is any limit documented by Apple or Microsoft?

Checked: 2026-12-06, against Microsoft KB Q59578 (Windows 3.x), Microsoft Learn EM_LIMITTEXT (updated 2021-04-27), The Old New Thing (2016-12-29), Microsoft blog posts on Windows 11 Notepad (2022), and Apple's TextEdit sample code v1.9 (2013-08-26). No Apple TextEdit User Guide page covers file size.

## Answer

Only the oldest Notepad has a documented limit. Microsoft's KB Q59578 says Windows 3.x Notepad refuses files over 54 KB and stops editing between 45 and 54 KB. The Windows 95 limit of 64 KB, the Windows 11 limit of about 1 GB, and every TextEdit figure come only from secondary sources or user reports. Microsoft documents no size limit for modern Notepad, and Apple documents none for TextEdit. In practice both are limited by memory and speed: they open files of tens to hundreds of MB, and slow down badly well before they refuse. Both have only a hard ceiling, with no 1 MiB-style cap, and neither has a documented editing-latency budget to compare with 33 ms.

## Findings

- Windows 3.0–3.11 Notepad: "Notepad cannot open a file that exceeds 54 kilobytes (K) in size and does not allow you to continue editing a file if the file size reaches between 45K and 54K". Text files "should be no larger than 45K". When you open an oversized file, it shows "File (filename) is too large for Notepad; use another editor to change the file". While editing, it may show "Insufficient memory to continue this operation". [1]
- Windows 95: Raymond Chen explains that the 64 KB text limit comes from the 16-bit controls, and that this limit "carried forward to Windows 95". Windows NT's standard controls "were 32-bit all the way through". The post is about the static control and mentions edit controls only in passing. It does not mention Notepad. [2] That Win95 Notepad's limit was 64 KB and that it offered WordPad for larger files rests only on Wikipedia, a secondary source. [6]
- Win32 edit control (classic Notepad on NT through Windows 10): the default user-typing limit is 32,767 characters until EM_LIMITTEXT is sent. With wParam 0, the limit becomes 0x7FFFFFFE for single-line controls and "-1" (effectively unbounded) for multiline controls. EM_LIMITTEXT does not limit text set by WM_SETTEXT. [3] So on NT-family systems the edit control sets no small limit. The size that actually opens depends on memory and the address space. Microsoft does not document a Notepad-specific number.
- Windows 11 Notepad uses RichEdit. Its engineer (Murray Sargent, 2022-02-22) wrote that "Notepad is often used to view large files, so high performance is important", that RichEdit's performance was improved for large ASCII files, that autoURL detection slows reading large files, and that "Large file performance needs more improvement". He gave no maximum size. [4]
- The Windows Insider blog (2022-06-09) announced performance improvements in Notepad 11.2205 "especially when scrolling very large files or replacing large amount of text". It gave no size limit. [5]
- A Windows 11 Notepad limit of about 1 GB, with a dialog for larger files, appears only in secondary sources (Wikipedia, Petri). Petri's testing also found editing near that size "almost impossible" because Notepad was slow to respond. Unsourced figures for Windows 8.1 (about 512 MB) and XP also circulate. No Microsoft source I found confirms them. [6][7]
- TextEdit: Apple's published TextEdit source (v1.9, 2013) has no file-size check, warning or refusal in Document.m or DocumentController.m. The only size-dependent code skips encoding validation in the save panel when (encodings × characters) ≥ 5,000,000, "Otherwise it's just too slow". [8][9]
- TextEdit lays text out non-contiguously (`setAllowsNonContiguousLayout:YES` in DocumentWindowController.m). On cocoa-dev, Apple engineer Ali Ozer pointed to this as why TextEdit loads a 65 MB file almost instantly. [10][11] This is the "lay out only what is needed" approach behind the 16 MiB option.
- User reports (anecdotal) describe TextEdit beachballing on a 10 MB file and struggling with a 40 MB file, hanging when scrolling a 5.5 GB file, and taking hours to load about 4.5 GB. In none of these reports does TextEdit refuse to open the file. [12]

## Sources

1. Microsoft KB Q59578 "Maximum File Size Limits for Notepad" (Windows 3.0–3.11, WfW 3.1x), archive at https://jeffpar.github.io/kbarchive/kb/059/Q59578, read 2026-12-06.
2. Raymond Chen, "The evolution of the text size limits related to the standard static control", The Old New Thing, 2016-12-29, https://devblogs.microsoft.com/oldnewthing/20161229-00/?p=95045, read 2026-12-06.
3. Microsoft Learn, "EM_LIMITTEXT message", updated 2021-04-27, https://learn.microsoft.com/en-us/windows/win32/controls/em-limittext, read 2026-12-06.
4. Murray Sargent, "Windows 11 Notepad", Math in Office blog (Microsoft), 2022-02-22, https://devblogs.microsoft.com/math-in-office/windows-11-notepad/, read 2026-12-06.
5. Windows Insider blog, "New updates for Notepad and Media Player for Windows Insiders", 2022-06-09, https://blogs.windows.com/windows-insider/2022/06/09/new-updates-for-notepad-and-media-player-for-windows-insiders/, read 2026-12-06.
6. Wikipedia, "Windows Notepad" (secondary), https://en.wikipedia.org/wiki/Windows_Notepad, seen via search 2026-12-06.
7. Petri, "Tip for Opening Large Text Files in Windows 11" (secondary), https://petri.com/tip-for-opening-large-text-files-in-windows-11/, seen via search 2026-12-06.
8. Apple TextEdit sample v1.9, Document.m, https://developer.apple.com/library/archive/samplecode/TextEdit/Listings/Document_m.html, read 2026-12-06.
9. Apple TextEdit sample v1.9, DocumentController.m, https://developer.apple.com/library/archive/samplecode/TextEdit/Listings/DocumentController_m.html, read 2026-12-06.
10. Apple TextEdit sample v1.9, DocumentWindowController.m, https://developer.apple.com/library/archive/samplecode/TextEdit/Listings/DocumentWindowController_m.html, seen via search 2026-12-06.
11. cocoa-dev, "TextEdit-speed file loading", 2008-02, https://lists.apple.com/archives/cocoa-dev/2008/Feb/msg02309.html, seen via search 2026-12-06.
12. Apple Developer Forums / Apple Community / MacRumors user reports (anecdotal): https://developer.apple.com/forums/thread/676755, https://discussions.apple.com/thread/253558569, https://forums.macrumors.com/threads/big-sur-beach-balls.2271266, seen via search 2026-12-06.

## Not settled

- Neither Microsoft nor Apple documents the current limit. Nothing from Microsoft confirms the Windows 11 Notepad figure of about 1 GB or what its dialog says. Nothing from Apple gives any TextEdit limit or behaviour.
- The TextEdit source is the 2013 sample (v1.9). The shipping TextEdit at the current macOS version may differ.
- No source gives either editor's per-keystroke latency at a given size, so how either compares with the 33 ms target at 1 MiB or 16 MiB is not settled. Measuring that would be an experiment, not research.
- Only secondary sources say Windows 95 Notepad's limit was 64 KB with a WordPad hand-off. The Old New Thing post explains the 64 KB control limit but does not name Notepad.
