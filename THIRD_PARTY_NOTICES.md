# Third-party notices

| Component | Version (pinned) | License | Notes |
|---|---|---|---|
| MuPDF (Artifex) | 1.24.10 (git tag, built in CI) | AGPL-3.0 | The whole application is therefore distributed under AGPL-3.0. Source must be offered to every recipient of the binaries. |
| Qt (Widgets, PrintSupport, Gui, Core) | 5.15.2 | LGPL-3.0 (dynamic linking) | Qt DLLs are shipped unmodified; Qt source: https://download.qt.io/ |
| Microsoft Visual C++ runtime / Universal CRT | v142 (14.29) | Microsoft redistributable terms | App-local deployment of the redistributable DLLs. |
| Inno Setup | 6.x | Inno Setup License | Used to build the installer only; not shipped. |

MuPDF bundles its own third-party libraries (FreeType, HarfBuzz, OpenJPEG, JBIG2dec, libjpeg, zlib, etc.);
see https://github.com/ArtifexSoftware/mupdf/tree/1.24.10/thirdparty for their licenses.

The application icon (resources/app.png/.ico) is original artwork for this project.
