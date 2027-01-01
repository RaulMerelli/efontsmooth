# eFontSmooth 0.2 beta for ArcaOS

Extract the release ZIP into a directory on ArcaOS. Keep that directory for
uninstallation.

If you build from source on Windows, run `build.cmd` for desktop smoothing and
`build.cmd ifi` for the optional driver. Copy the resulting `dist` directory
to ArcaOS.

Open an ArcaOS command prompt in the directory containing `INSTALL.CMD`.

1. Run `INSTALL.CMD` to install desktop font smoothing.
2. Optionally run `INSTALL.CMD IFI` to add the font driver.
3. Restart ArcaOS to activate the installed components.

`INSTALL.CMD IFI` installs only the additional driver. You can run it later.
The hook uses PM_ED_HOOKS / MODULENAME. The installer places EFONTIFI first
under PM_Font_Drivers and preserves the relative order of your other drivers.
If this version is already installed, running `INSTALL.CMD IFI` again also
applies that order. Restart ArcaOS for the change to take effect.

Run `UNINSTALL.CMD` from the same directory to unregister both components.
Restart ArcaOS. If a DLL was in use, run `UNINSTALL.CMD` again after restart.
For an upgrade, finish removal of the earlier version with its own package first.

See IFI.md for adapter details, SHA256SUMS for DLL digests and
THIRD-PARTY-NOTICES.md for licenses and corresponding source information.
