# Windows installer

How to stage and build is in `../../gui/README.md` ("Windows package").

Last package: 2026-12-30, `main` at d3d69de7, for the prerelease
[v2.70a-beta.3](https://github.com/HenryEwald/evolver/releases/tag/v2.70a-beta.3). Any later change to an executable
makes these SHA-256 hashes out of date:

- installer `7a2d064667c476f9226e1af477dc0767b56efc94a5a0af84d64cba595de32267`
- GUI `aa878574bccd80f00e25c42364818687d98eaf45df8684976874f0df7125968d`
- engine `5a270d70e0e68baf90ff23625ba17e1dc61d63c96cc029f05c7ef3ab1e373a1d`
- CLI `1e9635ed00827b3528020b370701826c9cb7eaeda8ba272e35ea0120785ea63f`

The staged manifest, CLI smoke and `evolver-gui.exe --verify-package` passed.
All 13 selected GUI routes passed. One unit check failed when Windows opened an
error dialog for an invalid executable. Its suite passed with OS error dialogs
suppressed. See [the checks](../../planning/gui/validation/github/checks.txt).
The uncommitted planning and ledger files at packaging time are outside the installer.

Before a stable release:

- Run `selftest.ps1` on it. This was not done: the development PC has Surface Evolver installed for daily use, and the
  test installs and removes the same application.
- Build it again on a PC with OCCT 7.8.1 if it must offer CAD import. This package was built with `-NoCad`, because
  the OCCT files were not on the development PC.
