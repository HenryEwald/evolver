# editor-command

**Goal.** Edit and run a saved command script from Editor.

**Preconditions.** Load `cube.fe`. Make a scratch `diagnostic.cmd` under the
test workspace containing `print 1`.

1. Open the script in Editor.
2. Change the line to `print 2`, save and reopen the file.
3. Run the script from Editor and read the resulting Console transcript.

**Expected.** The saved line survives reopening, and the run prints `2`
in the Console. See [Editor](../../../gui/user-guide.html#editor) and
[command syntax](../../../doc/commands.htm).

**Stop.** Stop on a save or run failure, or when the output appears.

**Budget.** One scratch script, one run, 4 minutes.
