# Windows installer

How to stage and build is in `../../gui/README.md` ("Windows package").

Last package: 2027-01-01, `main` at 33654456, for the prerelease
[v2.0-beta.1](https://github.com/HenryEwald/evolver/releases/tag/v2.0-beta.1).
The SHA-256 hashes apply to this build only.

- installer `f8294a2ea90bfdb93b4ee56c14b8bdee79282c376b1c2433035ebdbcec7ac6af`
- update package `3ebd371495be8a5e2aeb49c631259cfbc1a21bf25cc28b2d12362655c7f7f767`
- GUI `7acf204ab20106e7411487867d312c36c26d3043f0bb5ae43ec6bc5444293159`
- engine `b5c5cb1c6c33e8fad51f0059aba2309ef3a7e28fbd1b9a2ad0365741854a108c`
- CLI `71c22d0d2fb5781e1216f3497e93b70c1b81620dfc1673b0c5f9712cfd0e5fd4`

The downloaded installer and update package matched the local build. All 230
staged files matched the manifest. The CLI smoke test, 526 unit suites and 26
staged package checks passed, and 42 of 43 selected GUI routes (FIX-754 is
open). See [the checks](../../planning/gui/validation/beta-2.0/checks.txt).

`stage.ps1` also writes `SurfaceEvolver-<VERSION>-win64-update.evup`, which
installed copies from D-314 on download to update themselves. Upload it beside
the installer. Beta 1.5 and earlier use the installer for their next update.
Uninstalling removes every file named in the installed manifests and `.update`.

Before a stable release:

- Run `selftest.ps1` on it. This was not done: the development PC has Surface Evolver installed for daily use, and the
  test installs and removes the same application.
- Build it again on a PC with OCCT 7.8.1 if it must offer CAD import. This package was built with `-NoCad`, because
  the OCCT files were not on the development PC.
