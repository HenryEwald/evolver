# Windows installer

How to stage and build is in `../../gui/README.md` ("Windows package").

Last package: 2026-12-30, branch `claude/learn` at e9f4ced5, installer SHA-256
`3fb71fe3ada5960046d5b81c553ecbe8f7646ac2728df275cf8f23d5cdc6c4de`. All hashes are in
[the Learn final checks](../../planning/gui/validation/learn/final.txt). Any later change to an executable makes them
out of date.

Before shipping it:

- Run `selftest.ps1` on it. This was not done: the development PC has Surface Evolver installed for daily use, and the
  test installs and removes the same application.
- Build it again on a PC with OCCT 7.8.1 if it must offer CAD import. This package was built with `-NoCad`, because
  the OCCT files were not on the development PC.
