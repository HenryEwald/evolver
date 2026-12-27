# Windows installer

How to stage and build is in `../../gui/README.md` ("Windows package").

**The recorded package hashes are out of date** (2026-12-27): the engine, CLI, GUI and MCP server changed after the
last package (engine speed work, the `solve` command, the engine thread setting). `build.txt` and `MANIFEST.sha256` of
an earlier build do not describe the present sources. No package has been built since. Stage and record a new one,
and run `selftest.ps1` on it, before shipping.
