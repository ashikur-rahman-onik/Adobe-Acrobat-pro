# Windows 7 SP1 x64 manual test checklist

GitHub Actions cannot run Windows 7, so **nothing here is verified until you tick it on a real Windows 7 PC.**
Record results in the table; never mark an item passed unless you actually saw it work.

Before testing: Windows 7 must have **SP1** and update **KB2999226** (Universal CRT) or the CRT DLLs shipped
in the app folder will be used (they are app-local, so usually fine).

| # | Test | Result (Pass/Fail/Notes) |
|---|------|------|
| 1 | Portable ZIP: extract, run AcrobatXPDFStudio.exe — window appears | |
| 2 | Open a small PDF (File > Open) — page renders | |
| 3 | Scroll, PageUp/PageDown, page spinbox | |
| 4 | Zoom + / - / Fit Width / Fit Page / Ctrl+wheel | |
| 5 | Rotate | |
| 6 | Search a word, Enter, F3, Shift+F3 | |
| 7 | Password-protected PDF | |
| 8 | Open 3 PDFs in tabs, close tabs | |
| 9 | 500+ page PDF: open time ______ s, Task Manager memory ______ MB | |
| 10 | Zoom 3000% on a page — no crash, memory stays reasonable | |
| 11 | Print to a real printer / PDF printer | |
| 12 | Dark theme, restart, theme remembered | |
| 13 | Drag a PDF onto the window | |
| 14 | Installer: install, shortcuts, optional association task, uninstall | |
| 15 | Windows "Open with" > AcrobatX after installing with the association task | |
| 16 | If startup fails with "api-ms-win-... missing": note the exact DLL name and send it | |
