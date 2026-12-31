# Third-party notices

eFontSmooth uses the author's font engine, included under `library/font-engine`.

Original copyright and license notices are preserved in the source files.

| Component | License and notice files |
| --- | --- |
| Brotli | `licenses/Brotli.txt` |
| libjpeg-turbo | `licenses/libjpeg-turbo.md` and `licenses/IJG.txt` |
| libspng | `licenses/libspng.txt` |
| libtiff | `licenses/libtiff.md` |
| zlib | `licenses/zlib.txt` |
| EOT/MTX reader | `licenses/EOT-MTX.txt` and `licenses/EOT-MTX-PATENTS.txt` |
| Adobe Glyph List data | `licenses/Adobe-Glyph-List.txt` |
| Adobe CMap/JIS mapping data | `licenses/Adobe-CMap.txt` |
| Unicode mapping data | `licenses/Unicode.txt` |
| Additional source copyright and permission notices | `licenses/Source-Notices.txt` |
| Open Watcom compiler, SDK headers and runtime | `licenses/Open-Watcom.txt` |

## Corresponding source

**EOT/MTX reader.** The binary distribution includes the reader source and
local changes under `source/eot_mtx`, licensed under the Mozilla Public
License 2.0. The project source tree contains the complete build and
integration sources.

**Open Watcom.** The hook links the Watcom runtime. The bundled tools, headers
and libraries match the [official stable binary distribution](https://openwatcom.org/ftp/source/ow_portable_v2_stable.zip).
Its `lastrev.txt` records change 39037 (2026-04-23). The source tree records
the archive checksum and source-snapshot status in `toolchain/watcom/SOURCE.md`.
[Open Watcom source archives](https://openwatcom.org/ftp/source/)

### Bundled source comparisons

The comparison covers the files included in the repository. Counts below
ignore line-ending differences and exclude project-generated configuration
headers outside the bundled dependency directories.

| Upstream comparison | Result |
| --- | --- |
| [Brotli 1.2.0](https://github.com/google/brotli/tree/v1.2.0) | 10 of 32 files differ, including the decoder, dictionary and portability headers. |
| [libjpeg-turbo 3.2.1](https://github.com/libjpeg-turbo/libjpeg-turbo/tree/3.2.1) | 171 of 172 files match. The bundled libspng implementation in `src/spng/spng.c` has local changes. |
| [LibTIFF 4.7.2](https://download.osgeo.org/libtiff/tiff-4.7.2.tar.gz) | 26 of 54 files differ, including directory handling and codecs. |
| [zlib 1.4](https://github.com/madler/zlib/tree/v1.4) | All 30 bundled files match. |
| [libeot 0.01](https://dev-www.libreoffice.org/src/libeot-0.01.tar.bz2) | The EOT/MTX reader is adapted from libeot. The local tree includes separately named CTF and LZ decoder files. |

## Additional notices

The BDF CJK tables identify their X.Org encodings source as public domain.
The Unicode notice includes the older Johab mapping notice for the
corresponding generated table.

The additional source notices cover dependency files, including those
omitted from a linked binary.

This software is based in part on the work of the Independent JPEG Group.

Use, copying, modification or redistribution of the included Open Watcom
software signifies acceptance of the Sybase Open Watcom Public License 1.0.
Do not use that software if you do not accept its terms.
