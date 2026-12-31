# Open Watcom source and redistribution

The tools, headers and runtime libraries in this directory are redistributed
under the Sybase Open Watcom Public License 1.0, included as `license.txt`.
All 750 redistributed toolchain files match entries in the official
[Open Watcom portable v2 stable distribution](https://openwatcom.org/ftp/source/ow_portable_v2_stable.zip)
byte for byte. The archive's SHA-256 is
`46b7ed4298a76af7cf9206ae0842a043979c24515d0a8f805a1d1b5b24c3a0f3`.
Its `lastrev.txt` records Perforce change 39037, dated 2026-04-23.

Open Watcom publishes its [source archives](https://openwatcom.org/ftp/source/).
At the time of comparison, the portable daily source archive recorded change
39041. An exact source snapshot for change 39037 has not been verified.

The DLL links `clib3r.lib`, `os2386.lib`, `math387r.lib` and `emu387.lib` from
this distribution. Runtime licensing must be considered separately from the
mere use of a compiler; do not assume an unstated runtime exception.

Use, copying, modification or redistribution of the included Open Watcom
software signifies acceptance of its license. Do not use that software if
you do not accept the license terms.
