# OS/2 IFI adapter

`efontifi.dll` exposes font-engine faces through the OS/2 Intelligent Font
Interface. One adapter provides the same selection, metrics and rendering
paths for these formats:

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

Native OS/2 FON, OFM and combined fonts (CMB) use the ArcaOS font drivers.

Content recognition and validation use the font engine. Each collection face
retains its own public family and style names. Internal face identities keep
selection exact when several faces share a file.

The driver exposes the default face and the named instances of a variable font
as styles in the ArcaOS font dialog. Each instance retains its axis coordinates.
ArcaOS receives a one-bit glyph mask from the composited alpha channel of
COLR/CPAL glyphs. The smoothing hook composites their palette colors when it
can bind the installed outline font. Bitmap-only color fonts are skipped. Rotated or nonuniform
bitmap output and printer output have not been validated.

PSF files carry no family name. The driver uses the filename stem. On the
tested ArcaOS system, GPI passed both PSF versions to the driver when named
`.psfu`. If a console font ends in `.psf`, rename a copy to `.psfu` before loading it.

## Build and registration

Run `build.cmd ifi` on Windows with the bundled Open Watcom toolchain. The
result is `dist/efontifi.dll`. The target shares the complete engine source
inventory, with separate subsystem objects under `_build/ifi`.

The IFI driver is optional. Run `INSTALL.CMD IFI` and restart ArcaOS.
Presentation Manager then tries eFontSmooth first when opening a font.

The adapter links the independent font engine directly. Its source does not
call a FreeType library. GPI driver precedence still determines which driver
handles a format when several registered drivers support it.

## Metrics and execution

Character mapping uses the selected face without shaping or family fallback.
ABC requests use `glyph_horizontal_metrics`: simple static TrueType glyphs
read table metrics and bounds directly; other outlines are measured on demand.
A bounded cache retains horizontal measurements independently of full glyph
and vertical metrics.

The subsystem adapter uses GRE's shared allocator and a dedicated stack.
Catalog handles are allocated dynamically. Names and metrics remain available
when an idle engine is evicted; opening a context reloads that engine. The
residency target is eight engines, with active contexts protected from eviction.

For static TrueType collections, the catalog reads the tables needed for names
and metrics. Opening a face for drawing loads the complete collection. Variable
collections, CFF collections and faces that need additional metrics use the
full font engine during cataloging.

The smoothing hook prepares fonts, decodes containers and rasterizes on one
worker with a dedicated stack. Profile queries, native capture and GPI drawing
stay on the application thread. This also covers applications with small GUI
stacks and modal font dialogs.

The hook catalog recognizes TTF, OTF, TTC, OTC, WOFF, WOFF2 and EOT sources.
Its face list grows dynamically rather than stopping at 512 entries.
It renders the face selected by OS/2 and preserves native character positions.
Native bitmap capture remains the path for fixed strikes and private sources.

Reference: [IBM Intelligent Font Interface, release 10.2](https://hobbes.os2voice.org/sw/info/brochures/fontdriver.pdf).
