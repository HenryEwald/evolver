# Manual maintenance

The `.htm` files are both the user manual and runtime help content. Preserve
existing anchors, relative links, and simple HTML conventions. Edit the relevant
page directly; there is no documentation generator or frontend build.

Start with `commands.htm` for commands, `syntax.htm` for expressions,
`datafile.htm` for model declarations, and `quants.htm` for named quantities.
Check examples against the implemented syntax, and verify changed local links
and anchors. Keep the committed PDF untouched unless specifically updating that
artifact. `evolver.1` is duplicated in `../man/man1/evolver.1`; keep both copies
consistent when changing the man page.
