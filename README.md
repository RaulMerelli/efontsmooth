# eFontSmooth for OS/2

eFontSmooth brings system-wide font smoothing to OS/2 for the first time, with broad font format support and faster TrueType rendering in our benchmarks.

[Download eFontSmooth 0.1 beta for ArcaOS (ZIP)](https://github.com/RaulMerelli/efontsmooth/releases/latest/download/efontsmooth.zip)

![ArcaOS desktop with the Computer and Network folders open](docs/desktop.png)

*eFontSmooth is active system-wide. Menus, window titles, icon labels and window text are set to 8-point Droid Sans.*

![Stacked columns showing font selection and bitmap rasterization time for eFontSmooth and FreeType/2 1.3.4 on TTF and TTC](docs/ifi-benchmark.png)

Each column shows the mean of five runs in the same ArcaOS VM. Each run selects the first face five times at 22 pixels per em and requests 1,425 monochrome glyph bitmaps. Selection includes loading the font file, querying face metrics, opening the context and setting its size. Rasterization includes bitmap size queries and pixel output. Both drivers used the same files and alternated running first.

## Font formats supported

System-wide font smoothing works with the font drivers already installed on your system. Installing the optional eFontSmooth IFI driver adds support for the formats listed below.

| Format | Scope |
| --- | --- |
| TrueType (`.ttf`) | Static outline faces |
| OpenType/CFF (`.otf`) | Static CFF1 outline faces |
| WOFF and WOFF2 | Static TrueType or CFF payloads |
| TTC and OTC | Individual faces in static collections |
| EOT | Static embedded OpenType payloads |
| Windows FNT and FON | Bitmap strikes and collection resources |

## The engine

eFontSmooth runs on a font engine library built from scratch. The library is still a work in progress, written in portable C90 with Chromium as the target for rendering speed and quality.

The original eFontSmooth code is available under the [MIT License](LICENSE). Bundled third-party components retain their own licenses.

## Documents

[Build instructions](docs/BUILD.md) · [Installation](docs/INSTALL.md) · [Third-party notices](THIRD-PARTY-NOTICES.md)
