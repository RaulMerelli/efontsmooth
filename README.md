# eFontSmooth for OS/2

eFontSmooth brings system-wide font smoothing to OS/2 for the first time, with broad font format support and faster TrueType rendering in our benchmarks.

[Download eFontSmooth 0.2 beta for ArcaOS (ZIP)](https://github.com/RaulMerelli/efontsmooth/releases/latest/download/efontsmooth.zip)

![ArcaOS desktop with the Computer and Network folders open](docs/desktop.png)

*eFontSmooth is active system-wide. Menus, window titles, icon labels and window text are set to 8-point Droid Sans.*

[More ArcaOS screenshots](docs/screenshots/README.md)

![Stacked selection and rasterization times for TTF, TTC and OpenType/CFF with eFontSmooth and both FreeType/2 drivers](docs/ifi-benchmark.png)

*Each bar combines font selection and 1,425 glyph bitmap requests, averaged over six runs on the same files. FreeType/2 1.3.4 declined the OTF sample.*

[Benchmark methods and results](docs/BENCHMARKS.md)

## Font formats supported

System-wide font smoothing works with the font drivers already installed on your system. Installing the optional eFontSmooth IFI driver adds support for the formats listed below.

| Format | Scope |
| --- | --- |
| TrueType (`.ttf`) | Static outlines and named styles of variable TrueType fonts |
| OpenType/CFF (`.otf`) | Static CFF1 outlines and named styles of variable CFF2 fonts |
| WOFF and WOFF2 | TrueType or CFF outlines in a web font container |
| TTC and OTC | Individual faces in static collections |
| EOT | Static embedded OpenType payloads |
| PostScript Type 1 (`.pfa` and `.pfb`) | Standalone outline fonts |
| OpenType COLR/CPAL | One-bit masks through IFI, intrinsic glyph colors through the smoothing hook |
| BDF and PCF | Uncompressed X11 bitmap strikes at their native size |
| PC Screen Font (PSF1 and PSF2) | Use the `.psfu` extension in ArcaOS |
| Windows FNT and FON | Bitmap strikes and collection resources |

## The engine

eFontSmooth runs on a font engine library built from scratch. The library is still a work in progress, written in portable C90 with Chromium as the target for rendering speed and quality.

The original eFontSmooth code is available under the [MIT License](LICENSE). Bundled third-party components retain their own licenses.

## Documents

[Build instructions](docs/BUILD.md) · [Installation](docs/INSTALL.md) · [Third-party notices](THIRD-PARTY-NOTICES.md)
