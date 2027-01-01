# ArcaOS benchmarks

The tests compare eFontSmooth with FreeType/2 1.3.4 from the ArcaOS test installation and [FreeType/2 2.0.0 beta 1](https://github.com/altsan/os2-freetype-ifi/releases/tag/v2.0.0-beta.1). The timings were recorded on IFI build `e6d298fe034ae64b` (SHA-256 prefix), before the 0.2 beta color compositing fix.

## Font selection and rasterization

Each run selected the first face five times at 22 pixels per em and requested 1,425 monochrome glyph bitmaps. Selection includes loading the file, querying metrics, opening the context and setting its size. Rasterization includes bitmap size queries and pixel output.

The four samples use Source Sans 3 Regular outlines. The collections contain renamed test faces. Times below are means in milliseconds from six runs in the same VM, one for each driver order. N/A means the driver declined the sample.

| Sample | Phase | eFontSmooth | FreeType/2 1.3.4 | FreeType/2 2.0 beta 1 |
| --- | --- | ---: | ---: | ---: |
| TTF | Selection | 5.0 | 4.3 | 2.0 |
|  | Rasterization | 99.5 | 278.5 | 241.5 |
| TTC | Selection | 4.2 | 3.5 | 3.8 |
|  | Rasterization | 104.7 | 267.2 | 264.8 |
| OTF (CFF) | Selection | 3.5 | N/A | 3.8 |
|  | Rasterization | 32.0 | N/A | 163.2 |
| OTC (CFF) | Selection | 7.0 | N/A | N/A |
|  | Rasterization | 31.3 | N/A | N/A |

## Loading the same files from cache

The test program read each file into the guest disk cache before timing the three drivers. It rotated driver order for each path across six passes. The numbers are median cumulative `load` times in milliseconds. TTF and TTC include only paths for which all three drivers returned metrics for every advertised face. The OTF row covers files opened by eFontSmooth and FreeType/2 2.0 beta 1.

| Format | Registrations compared | eFontSmooth | FreeType/2 1.3.4 | FreeType/2 2.0 beta 1 |
| --- | ---: | ---: | ---: | ---: |
| TTF | 242 | 54.9 | 91.9 | 55.5 |
| TTF (equal face counts) | 207 | 28.6 | 51.5 | 37.3 |
| TTF (extra named styles) | 4 | 19.8 | 0.8 | 0.7 |
| TTC | 52 | 57.7 | 1,949.2 | 127.1 |
| TTF + TTC | 294 | 115.7 | 2,040.7 | 179.7 |
| OTF | 37 | 4.2 | N/A | 18.1 |

The two TTF subsets are included in the TTF total. For Bahnschrift, Segoe UI Variable, Sitka Text and Roboto, eFontSmooth exposed 15, 15, 18 and 18 selectable faces respectively. Both FreeType/2 builds exposed one per file. On TTF and TTC combined, eFontSmooth finished ahead of both FreeType/2 drivers in all six paired passes.

One complete pass established coverage across all 979 registrations. eFontSmooth returned usable metrics for 943, FreeType/2 1.3.4 for 295 and FreeType/2 2.0 beta 1 for 332. Repeated registrations count as separate requests. An additional three-driver pass stopped in the beta DLL. The six timed passes used the 331 comparable registrations. The final eFontSmooth build also repeated the full list and matched the pre-optimization build’s face counts and metrics.

A separate compatibility test for eFontSmooth 0.3 used the same 979 registrations. ArcaOS loaded and unloaded all 979 entries and reported a named face for every registration. The updated eFontSmooth IFI returned metrics for all faces in 957 registrations. The native ArcaOS drivers handled the remaining 22 (seven OS/2 FON, fourteen OFM and one CMB).
