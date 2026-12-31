# Building eFontSmooth

## Build on Windows

From the repository root, run `build.cmd` to build the system-wide smoothing hook. The build uses the bundled Open Watcom Make, C compiler and linker. No additional compiler or language runtime is required.

To build the optional IFI driver as well, run `build.cmd ifi`.

| Command | Purpose | Output |
| --- | --- | --- |
| `build.cmd` | Build the OS/2 smoothing hook and prepare the installation files | `dist/efontsm.dll` |
| `build.cmd ifi` | Build the optional multi-format IFI driver | `dist/efontifi.dll` |
| `build.cmd engine` | Build the standalone font engine library | `dist/fontengine.lib` |

Run `build.cmd -n` to preview the build commands. Run `build.cmd clean` to remove generated objects, logs and binaries.

## Build process and logs

The wrapper sets the bundled toolchain path, skips external make initialization files and rebuilds all sources for the selected target.

For the smoothing hook, compiler logs are in `_build/logs/` and the linker log is `_build/link.log`. The IFI build keeps its objects and logs in a separate tree under `_build/ifi/`.

## Font engine

The standalone library builds independently of the smoothing hook. Its sources are in `library/font-engine/`.

The public API starts in `fontengine/abi/FontEngineAbi.h` under that directory. The library exports `font_engine_get_abi` and uses the naming prefixes `FontEngine`, `FONT_ENGINE_` and `fe_`.

## Smoothing hook and IFI driver

Both targets use the engine sources listed in `library/font-engine/sources.mif`. Open Watcom Make generates the linker response files from that list during the build.

The smoothing hook uses `build/adapters.mif` for its source rules and `build/efontsm.lnk` for linking.

The optional IFI driver builds with `build/ifi.mak`. It runs alongside the installed TrueType driver. Its OS/2 subsystem build uses GRE's shared allocator and a dedicated stack, and omits the standard C application startup code.

See the [IFI driver documentation](IFI.md) for supported formats and implementation details.
