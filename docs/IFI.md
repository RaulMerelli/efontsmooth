# OS/2 IFI adapter

`efontifi.dll` exposes font-engine faces through the OS/2 Intelligent Font
Interface. One adapter provides the same selection, metrics and rendering
paths for these formats:

| Format | Scope |
| --- | --- |
| TrueType (`.ttf`) | Static outline faces |
| OpenType/CFF (`.otf`) | Static CFF1 outline faces |
| WOFF and WOFF2 | Static TrueType or CFF payloads |
| TTC and OTC | Individual faces in static collections |
| EOT | Static embedded OpenType payloads |
| Windows FNT and FON | Bitmap strikes and collection resources |

Content recognition and validation use the font engine. Each collection face
retains its own public family and style names. Internal face identities keep
selection exact when several faces share a file.

The optional driver exposes static, monochrome faces. It skips faces marked
as variable or color. CFF2, font-palette conversion, rotated or nonuniform
bitmap output, and printer output have not been validated.

## Build and registration

Run `build.cmd ifi` on Windows with the bundled Open Watcom toolchain. The
result is `dist/efontifi.dll`. The target shares the complete engine source
inventory, with separate subsystem objects under `_build/ifi`.

The IFI driver is optional. To install it, run `INSTALL.CMD IFI`.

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
The smoothing hook prepares fonts, decodes containers and rasterizes on one
worker with a dedicated stack. Profile queries, native capture and GPI drawing
stay on the application thread. This also covers applications with small GUI
stacks and modal font dialogs.

The hook catalog recognizes TTF, OTF, TTC, OTC, WOFF, WOFF2 and EOT sources.
Its face list grows dynamically rather than stopping at 512 entries.
It renders the face selected by OS/2 and preserves native character positions.
Native bitmap capture remains the path for fixed strikes and private sources.

Reference: [IBM Intelligent Font Interface, release 10.2](https://hobbes.os2voice.org/sw/info/brochures/fontdriver.pdf).
