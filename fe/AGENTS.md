# Models and Evolver scripts

Files ending in `.fe` are Surface Evolver datafiles; `.cmd` files here are Evolver
command-language programs, not Windows command scripts. Read `README-cmd.txt` and
the header comments of a script before using or changing it.

Preserve oriented element IDs, body volumes, constraints, and the intended model
type. Follow the surrounding syntax; consult `../doc/datafile.htm`,
`../doc/commands.htm`, and `../doc/syntax.htm` for language details.

Validate changed models by loading them with `../bin/evolver -x` and exercising
their intended commands. Run from the repository root with `EVOLVERPATH` including
both `fe` and `doc`; use a compatible model when testing a `.cmd` library. Avoid
graphics commands in unattended runs. Keep generated dumps, exports, and logs out
of commits unless they are intentional fixtures. Describe expected numerical or
geometric behavior when adding an example.
