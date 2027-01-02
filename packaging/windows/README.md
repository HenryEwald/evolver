# Windows installer

How to stage and build is in `../../gui/README.md` ("Windows package").

Last package: 2027-01-01, `main` at 56055f3e, for the prerelease
[v2.70a-beta.5](https://github.com/HenryEwald/evolver/releases/tag/v2.70a-beta.5).
The SHA-256 hashes apply to this build only.

- installer `1c9035e664049d891401624d2bc2064d8b49ebaf449ec802002b72e1a4304da7`
- GUI `8a30b2834400053dcbecc93fc609710cbc1add9cb9bfb6cbbca6219b99c0ed32`
- engine `f5ced7bf1fab3d383c21cfbd82f1061ed6f89579636b92f41368419ce9f8f781`
- CLI `6bdd78fd3282efc97207a8d75bc9c9bd37d555fbb5dfe924c912150b0675e136`

The downloaded installer matched the local build. All 214 staged files matched
the manifest. The CLI smoke test, 295 selected GUI checks and 26 staged package
checks passed. See [the checks](../../planning/gui/validation/beta-1.5/checks.txt).

`stage.ps1` also writes `SurfaceEvolver-<VERSION>-win64-update.evup`, which
installed copies from D-314 on download to update themselves. Upload it beside
the installer. Beta 1.5 and earlier use the installer for their next update.
Uninstalling removes every file named in the installed manifests and `.update`.

Before a stable release:

- Run `selftest.ps1` on it. This was not done: the development PC has Surface Evolver installed for daily use, and the
  test installs and removes the same application.
- Build it again on a PC with OCCT 7.8.1 if it must offer CAD import. This package was built with `-NoCad`, because
  the OCCT files were not on the development PC.
