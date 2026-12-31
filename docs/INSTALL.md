# eFontSmooth 0.1 beta for ArcaOS

When building from source, `build.cmd` prepares the `dist` directory on Windows.
To include the optional IFI driver, also run `build.cmd ifi`.

Copy `dist` to ArcaOS and keep it through uninstallation.
From an ArcaOS command prompt in that directory:

1. Run `INSTALL.CMD` to install desktop font smoothing.
2. Optionally run `INSTALL.CMD IFI` to add the font driver.
3. Restart ArcaOS to activate the installed components.

`INSTALL.CMD IFI` installs only the additional driver. You can run it later.
The hook uses PM_ED_HOOKS / MODULENAME. The driver adds EFONTIFI under
PM_Font_Drivers alongside your existing drivers. Driver precedence determines
which driver handles a file when multiple drivers recognize it.

Run `UNINSTALL.CMD` from the same directory to unregister both components.
Restart ArcaOS. If a DLL was in use, run `UNINSTALL.CMD` again after restart.
For an upgrade, finish removal of the earlier version with its own package first.

See IFI.md for adapter details, SHA256SUMS for DLL digests and
THIRD-PARTY-NOTICES.md for licenses and corresponding source information.
