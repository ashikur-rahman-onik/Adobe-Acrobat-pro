# AcrobatX PDF Studio

A lightweight native Windows PDF reader (C++17, Qt 5.15, MuPDF), targeting **Windows 7 SP1 x64** with 4 GB RAM.
License: AGPL-3.0 (required by MuPDF). Free, offline, no telemetry.

## Status — read this first

**Early version 0.1.0. It has NOT been compiled or tested yet.** The code was written without access to the
Qt/MuPDF toolchain; the first GitHub Actions run will probably show a few compile errors to fix.
Windows 7 compatibility is **unverified** (see `docs/WIN7_TEST_CHECKLIST.md`).

| Feature | State |
|---|---|
| Open PDF (dialog, recent, drag & drop, command line / double-click) | written, untested |
| Tabs, multiple documents | written, untested |
| Continuous scrolling, lazy rendering, byte-budgeted page cache | written, untested |
| Zoom 25%–6400% (clip-only rendering at high zoom), fit width/page, rotate | written, untested |
| Search + highlight, next/previous | written, untested |
| Password-protected PDFs | written, untested |
| Print (200 dpi raster), Save a copy | written, untested |
| Light/dark theme, settings, portable mode (`portable.flag`) | written, untested |
| Full screen | written, untested |
| Smoke test (open, render, rotate, search) | written, runs in CI |
| Installer (Inno Setup) with optional PDF registration, portable ZIP | written, untested |
| Single window: opening another PDF (double-click) adds a tab to the running window | written, untested |
| Text selection (drag, double-click word, triple-click line, auto-scroll), Copy, Select All, context menu, Hand tool | written, untested |
| Find bar (Ctrl+F, Enter / Shift+Enter, live count, background search, highlighted hits) + results list | written, untested |
| Side panel: page thumbnails (lazy), bookmarks, search results (F4 to toggle) | written, untested |
| Zoom box (type any %), page box with "/ N" | written, untested |
| **Not implemented yet** | single-page & two-page modes, presentation mode, hyperlinks, attachments, merge/split/extract/reorder/delete pages, image export, image→PDF, annotations, settings window, toolbar customization, languages, print preview, right-side tool panel, custom title bar, x86 build. Search is case-insensitive only (MuPDF limitation). |

## Build (no local tools needed)

1. Create a new GitHub repository, upload all files/folders of this project (including `.github`).
2. Open **Actions → Windows Build → Run workflow**.
3. When finished, download the artifact **AcrobatX-PDF-Studio-x64** (portable ZIP + Setup EXE).
4. If the run fails, open the failed step, copy the red error text and send it back; fix, re-run.

## বাংলায় ধাপগুলো

1. github.com এ লগইন করে **New repository** চাপুন (নাম: `AcrobatX-PDF-Studio`, Public)।
2. ZIP ফাইলটি Extract করুন। রিপোজিটরিতে **Add file → Upload files** চাপুন এবং Extract করা ফোল্ডারের ভেতরের **সব ফাইল ও ফোল্ডার** (`.github`, `src`, `installer`, `tests`, `resources`, `docs` সহ) টেনে এনে ছাড়ুন, তারপর **Commit changes**।
3. যদি `.github` ফোল্ডার আপলোড না হয়: **Add file → Create new file**, নামের ঘরে `.github/workflows/windows-build.yml` লিখুন এবং `windows-build.yml` ফাইলের লেখা কপি-পেস্ট করে Commit করুন।
4. উপরের **Actions** ট্যাবে যান → বাঁদিকে **Windows Build** → **Run workflow** (সবুজ বাটন)।
5. ১৫–৩০ মিনিট অপেক্ষা করুন। সবুজ টিক এলে রান-এ ক্লিক করে নিচে **Artifacts** থেকে `AcrobatX-PDF-Studio-x64` ডাউনলোড করুন।
6. লাল ✗ এলে ব্যর্থ ধাপে ক্লিক করে শেষের লাল error লেখাগুলো কপি করে আমাকে পাঠান।
