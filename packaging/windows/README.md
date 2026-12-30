# Windows installer

How to stage and build is in `../../gui/README.md` ("Windows package").

Last package: 2026-12-30, `main` at 3badb752, published as the prerelease
[v2.70a-beta.2](https://github.com/HenryEwald/evolver/releases/tag/v2.70a-beta.2). Any later change to an executable
makes these SHA-256 hashes out of date:

- installer `5ab04a3b6b033f863c3cb9865299a101d513c823c6ed07ae25304961f0b34e85`
- GUI `97676dd2a852b0f1799b0b41e4306f7b3d274296f00862d8c7e68364e9016519`
- engine `5a270d70e0e68baf90ff23625ba17e1dc61d63c96cc029f05c7ef3ab1e373a1d`
- CLI `1e9635ed00827b3528020b370701826c9cb7eaeda8ba272e35ea0120785ea63f`

Checked on the staged files: the manifest, the CLI smoke test, all unit suites, eight GUI routes and
`evolver-gui.exe --verify-package`. `build.txt` reports a modified tree because `planning/gui/fix-ledger.md` had
uncommitted entries. It is not packaged.

Before a stable release:

- Run `selftest.ps1` on it. This was not done: the development PC has Surface Evolver installed for daily use, and the
  test installs and removes the same application.
- Build it again on a PC with OCCT 7.8.1 if it must offer CAD import. This package was built with `-NoCad`, because
  the OCCT files were not on the development PC.
