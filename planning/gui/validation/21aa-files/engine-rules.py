"""21aa: measure file, dynamic and prompting commands on the native CLI.

Each probe writes one program p.cmd into a fresh temporary directory, reads it
into bin/evolver.exe with cube.fe loaded, then runs the `after` commands and
`q q`.  The directory also holds two.fe (cube.fe whose read section prints
"two loaded"), q.cmd (prints "inner q") and an empty directory sub/.  One line
per probe goes to engine-rules.txt: the program, the exit code, the program's
standard output (prompts, echoes and the banner removed), standard error
(ERROR/WARNING lines) and every file the program wrote or changed.
Usage (repository root): py -3 planning/gui/validation/21aa-files/engine-rules.py
"""
import os, subprocess, tempfile, shutil

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", "..", ".."))
EXE = os.path.join(ROOT, "bin", "evolver.exe")
ENV = dict(os.environ, EVOLVERPATH=os.path.join(ROOT, "fe") + ";" + os.path.join(ROOT, "doc"))

A = 'print "after_read"\n'
COUNT = 'print "after_read"\nprint vertex_count\n'
PROBES = [
    ("# read", None),
    ("read", 'print "one"\nread "q.cmd"\nprint "two"\n'),
    ("read_variable", 'nm := "q.cmd"\nread nm\n'),
    ("read_sprintf", 'read sprintf "%s.cmd", "q"\n'),
    ("read_bare", 'print "one"\nread\nprint "two"\n'),
    ("read_missing", 'print "one"\nread "nope.cmd"\nprint "two"\n'),
    ("read_number", 'read 3\n'),
    ("read_in_block", '{ print "one"; read "q.cmd"; print "two" }\nprint "three"\n'),
    ("read_in_procedure", 'procedure pp() { print "in"; read "q.cmd"; print "out" }\npp()\nprint "after"\n'),
    ("read_in_loop", 'ii := 0\nwhile ii < 2 do { ii += 1; read "q.cmd" }\n'),
    ("read_redirected", 'read "q.cmd" >> "r.txt"\nprint "after"\n'),
    ("# load, permload, addload", None),
    ("load", 'print "one"\nload "two.fe"\nprint "two"\n', COUNT),
    ("load_no_suffix", 'load "two"\n', COUNT),
    ("load_in_block", '{ print "one"; load "two.fe"; print "two" }\nprint "three"\n', COUNT),
    ("load_in_procedure", 'procedure pp() { print "in"; load "two.fe"; print "out" }\npp()\nprint "after"\n', COUNT),
    ("load_datafilename", 'vertex[1].x := 0.5\nload datafilename\n', 'print "after_read"\nprint vertex[1].x\n'),
    ("load_missing", 'print "one"\nload "nope.fe"\nprint "two"\n', COUNT),
    ("load_number", 'load 3\n', COUNT),
    ("load_then_variable", 'kk := 5\nperm_kk ::= 6\nload "two.fe"\n', 'print "after_read"\nprint kk\nprint perm_kk\n'),
    ("permload_top", 'print "one"\npermload "two.fe"\nprint "two"\n', COUNT),
    ("permload_in_block", '{ print "one"; permload "two.fe"; print "two" }\nprint "three"\n', COUNT),
    ("permload_in_command", 'cc := { print "c1"; permload "two.fe"; print "c2" }\ncc\nprint "after"\n', COUNT),
    ("permload_in_permanent", 'pc ::= { print "p1"; permload "two.fe"; print "p2" }\npc\nprint "after"\n', COUNT),
    ("permload_typed", 'pc ::= { print "p1"; permload "two.fe"; print "p2" }\n', 'pc\nprint "after_read"\nprint vertex_count\n'),
    ("permload_typed_read", 'pc ::= { permload "two.fe"; read "q.cmd"; print "p2" }\n', 'pc\nprint "after_read"\n'),
    ("permload_typed_direct", 'print "one"\n', 'permload "two.fe"\nprint "after_read"\nprint vertex_count\n'),
    ("permload_typed_definition", 'print "one"\n',
     'pc ::= { print "p1"; permload "two.fe"; print "p2" }\npc\nprint "after_read"\nprint vertex_count\n'),
    ("permload_missing", 'permload "nope.fe"\nprint "two"\n', COUNT),
    ("addload", 'print vertex_count\naddload "two.fe"\nprint vertex_count\nprint body_count\n'),
    ("addload_datafilename", 'addload datafilename\nprint vertex_count\n'),
    ("addload_missing", 'addload "nope.fe"\nprint "two"\n'),
    ("addload_in_block", '{ addload "two.fe"; print vertex_count }\nprint "after"\n'),
    ("# dump", None),
    ("dump", 'dump "d.dmp"\nprint "after"\n'),
    ("dump_default", 'dump\n'),
    ("dump_sprintf", 'dump sprintf "d%d.dmp", 3\n'),
    ("dump_number", 'dump 3\n'),
    ("dump_redirected", 'dump "e.dmp" >> "r.txt"\n'),
    ("dump_in_procedure", 'procedure pp(real kk) { dump sprintf "k%g.dmp", kk }\npp(2)\n'),
    ("# logfile, keylogfile", None),
    ("logfile", 'logfile "l.txt"\nprint "logged"\nlogfile off\nprint "not logged"\n'),
    ("logfile_on", 'logfile on\nprint "logged on"\nlogfile off\n'),
    ("logfile_bare", 'logfile\nprint "logged bare"\nlogfile off\n'),
    ("logfile_number", 'logfile 3\n'),
    ("logfile_resume", 'logfile "l.txt"\nlogfile off\nlogfile on\nprint "resumed"\nlogfile off\n'),
    ("keylogfile", 'keylogfile "k.txt"\nprint "keyed"\nkeylogfile off\n'),
    ("# system, chdir", None),
    ("system", 'system "echo sys > s.txt"\nprint "after"\n'),
    ("system_sprintf", 'system sprintf "echo %d > s2.txt", 5\n'),
    ("system_failure", 'system "exit 3"\nprint "after"\n'),
    ("system_number", 'system 5\n'),
    ("chdir", 'chdir "sub"\nprint "c" >> "in-sub.txt"\n'),
    ("chdir_missing", 'print "one"\nchdir "nope"\nprint "two"\n'),
    ("chdir_backslash", 'chdir "sub\\\\"\nprint "c" >> "bs.txt"\n'),
    ("chdir_number", 'chdir 3\n'),
    ("# exec", None),
    ("exec", 'exec "print 5"\nprint "after"\n'),
    ("exec_sprintf", 'exec sprintf "print %d", 6\n'),
    ("exec_two", 'exec "print 1; print 2"\n'),
    ("exec_assign", 'exec "vv := 3"\nprint vv\n'),
    ("exec_define", 'exec sprintf "define vertex attribute prop%d real", 2\nprint vertex[1].prop2\n'),
    ("exec_syntax", 'print "one"\nexec "print +"\nprint "two"\n'),
    ("exec_error", 'print "one"\nexec "print 1/0"\nprint "two"\n'),
    ("exec_abort", 'print "one"\nexec "abort"\nprint "two"\n'),
    ("exec_procedure", 'procedure pp(real kk) { exec sprintf "print %g", kk*2 }\npp(4)\n'),
    ("exec_local", 'procedure pp(real kk) { local mm; mm := 3; exec "print mm" }\npp(4)\n'),
    ("exec_parameter", 'procedure pp(real kk) { exec "print kk" }\npp(4)\n'),
    ("exec_escaped_newline", 'exec "print 1\\nprint 2"\n'),
    ("exec_definition", 'exec "ee := { print 44 }"\nee\n'),
    ("exec_quote", 'exec "print \\"eq\\""\n'),
    ("exec_number", 'exec 5\n'),
    ("exec_redirected", 'exec "print 9" >> "x.txt"\n'),
    ("exec_load", 'print "one"\nexec "load \\"two.fe\\""\nprint "two"\n', COUNT),
    ("# backquoted commands", None),
    ("backquote_print", 'print `print "bq"`, 5\n'),
    ("backquote_assign", 'vv := `ww := 3`, ww*2\nprint vv\n'),
    ("backquote_two", 'print ` print 1; print 2 ` , 7\n'),
    ("backquote_space", 'print `print "sp"` , 8\n'),
    ("backquote_in_expression", 'print 1 + `print "x"`, 2\n'),
    ("backquote_printf", 'printf "%g\\n", `print "pf"`, 3\n'),
    ("backquote_local", 'vv := `local qq; qq := 4`, 1\nprint qq\n'),
    ("backquote_multiline", 'vv := `\n  ww := 3\n  print "ml"\n`, ww*2\nprint vv\n'),
    ("backquote_multiline_print", 'print `\n  print "mp"\n`, 4\n'),
    ("backquote_in_procedure", 'procedure pp() { vv := `print "bp"`, 3; print vv }\npp()\n'),
    ("backquote_nested_block", 'vv := `{ print "nb"; ww := 2 }`, ww\nprint vv\n'),
    ("backquote_sum", 'vv := 1 + `ww := 3`, ww\nprint vv\n'),
    ("backquote_condition", 'if `print "c"`, 1 then print "yes"\n'),
    ("backquote_string", 'ss := `print "s"`, "text"\nprint ss\n'),
    ("backquote_then_same_line", 'vv := `ww := 1`, 3; print "x"; print "y"\n'),
    ("backquote_then_next_line", 'vv := `ww := 1`, 3\nprint "x"\nprint "y"\n'),
    ("backquote_block_then", '{ vv := `ww := 1`, 3; print "x" }\nprint "y"\n'),
    ("backquote_procedure_then", 'procedure pp() { vv := `ww := 1`, 3; print "x"; print "y" }\npp()\n'),
    ("backquote_procedure_last", 'procedure pp() { print "x"; vv := `ww := 1`, 3 }\npp()\nprint vv\n'),
    ("backquote_loop", 'ii := 0\nwhile ii < 2 do { ii += 1; vv := `print "lp"`, ii }\nprint vv\n'),
    ("backquote_print_only", 'print `ww := 1`, 3\nprint "next"\n'),
    ("backquote_compound", 'vv := `ww := 2`, ww\nvv += 1\nprint vv\n'),
    ("backquote_compound_op", 'vv := 1\nvv += `ww := 2`, ww\nprint vv\n'),
    ("backquote_array", 'define aa real[2]\naa[1] := `ww := 2`, ww\nprint aa[1]\n'),
    ("backquote_attribute", 'vertex[1].x := `ww := 0.5`, ww\nprint vertex[1].x\n'),
    ("backquote_nested", 'vv := `uu := `ww := 2`, ww`, uu\nprint vv\n'),
    ("backquote_return", 'function real ff(real bb) { return `print "r"`, bb }\nprint ff(2)\n'),
    ("backquote_missing_comma", 'print `print 1` 5\n'),
    ("backquote_statement", '`print 1`, 2\n'),
    ("# subcommand", None),
    ("subcommand", 'print "one"\nsubcommand\nprint "sub"\nq\nprint "two"\n'),
    ("subcommand_error", 'subcommand\nprint 1/0\nprint "sub2"\nq\nprint "two"\n'),
    ("subcommand_in_block", '{ subcommand; print "inblock" }\nprint "s1"\nq\nprint "two"\n'),
    ("subcommand_abort", 'subcommand\nabort\nprint "sub2"\nq\nprint "two"\n'),
    ("subcommand_nested", 'subcommand\nsubcommand\nprint "deep"\nq\nq\nprint "two"\n'),
    ("subcommand_load", 'subcommand\nload "two.fe"\nq\nprint "two"\n', COUNT),
    ("subcommand_definition", 'subcommand\nss := 4\nq\nprint ss\n'),
    ("# list reports", None),
    ("list_topinfo", 'list topinfo\n'),
    ("list_bottominfo", 'list bottominfo\n'),
    ("list_procedures", 'procedure pp() { print 1 }\nlist procedures\n'),
    ("list_attributes", 'list attributes\n'),
    ("list_constraint_none", 'list constraint 1\n'),
    ("list_quantity_none", 'list quantity qq\n'),
    ("list_topinfo_redirected", 'list topinfo >> "t.txt"\nprint "after"\n'),
    ("# redirection of other commands", None),
    ("call_pipe", 'cc := { print "zz" }\ncc | "sort > c.txt"\n'),
    ("call_append", 'cc := { print "za" }\ncc >> "ca.txt"\ncc >> "ca.txt"\n'),
    ("procedure_redirect", 'procedure pp() { print "pr" }\npp() >> "pr.txt"\n'),
    ("go_redirect", 'g 1 >> "g.txt"\nprint "after"\n'),
    ("foreach_redirect", 'foreach vertex vv where id < 3 do print vv.id >> "fe.txt"\n'),
    ("list_redirect", 'list vertex where id < 2 >>> "lv.txt"\n'),
    ("set_redirect", 'set vertex[1] x 0.25 >> "st.txt"\nprint vertex[1].x\n'),
    ("block_redirect", '{ print "b1"; list topinfo } >> "bk.txt"\n'),
    ("second_redirect", 'list topinfo >> "a.txt" >> "b.txt"\n'),
    ("subcommand_redirect", 'subcommand >> "sc.txt"\nprint "in"\nq\nprint "out"\n'),
    ("assign_redirect", 'vv := 3 >> "as.txt"\nprint vv\n'),
    ("call_pipe_variable", 'cc := { print "zv" }\nnm := "sort > cv.txt"\ncc | nm\n'),
    ("# graphics menu", None),
    ("menu_off", 'P\n6\nm.off\nprint "after"\n'),
    ("menu_triangle", 'P\n4\nm.tri\nprint "after"\n'),
    ("menu_softimage", 'P\n5\nsoft\nprint "after"\n'),
    ("menu_cancel", 'P\n0\nprint "after"\n'),
    ("menu_quoted", '\'P\'\n6\nq.off\nprint "after"\n'),
    ("menu_numbered", 'P 6\nn.off\nprint "after"\n'),
    ("menu_in_block", '{ P; print "inblock" }\n6\nb.off\nprint "after"\n'),
    ("menu_postscript", 'P\n3\nn\nn\nn\nn\nm.eps\nprint "after"\n'),
    ("menu_pixar", 'P\n1\nm.pix\nprint "after"\n'),
    ("menu_oogl", 'P\n2\nm.oogl\nprint "after"\n'),
    ("menu_postscript_answers", 'P\n3\nn\nn\nn\nm\nprint "after"\n'),
    ("menu_binary_off", 'P\n7\nm.boff\nprint "after"\n'),
    ("menu_redefined", 'P :::= { print "mine" }\nP\nprint "after"\n'),
    ("menu_redirected", 'P >> "menu.txt"\n6\nr.off\nprint "after"\n'),
    ("menu_bad_choice", 'P\n9\nprint "after"\n'),
    ("postscript", 'postscript "ps.eps"\nprint "after"\n'),
    ("postscript_sprintf", 'postscript sprintf "%s.%03d", "pp", 7\nprint "after"\n'),
    ("ooglfile", 'ooglfile "oo"\n'),
    ("binary_off_file", 'binary_off_file "bo.off"\n'),
    ("# shell", None),
    ("shell", 'print "one"\nshell\nexit\nprint "two"\n'),
]

TWO = None


def clean_stdout(text, program):
    echoed = {l.strip() for l in program.splitlines() if l.strip()}
    out = []
    text = text.replace("\r\n", "\n")
    at = text.rfind("more> }\n")
    text = text[at + 8:] if at >= 0 else text
    for line in text.split("\n"):
        line = line.replace("Enter command: ", "").strip()
        if not line or line.startswith("more>") or line in echoed:
            continue
        if line.startswith("Enter new datafile name"):
            line = "<datafile prompt>"
        out.append(line)
    return out


def main():
    global TWO
    cube = os.path.join(ROOT, "fe", "cube.fe")
    base = open(cube, "rb").read().decode("latin-1")
    TWO = base[:base.index("\nread")] + '\nread\nprint "two loaded"\n'
    lines = ["# 21aa file, dynamic and prompting commands measured on the native CLI (bin/evolver.exe, cube.fe).",
             "# program => exit code | stdout | stderr errors | files written or changed.  after_read is the",
             "# master's own print after the read, so its absence means the CLI stopped reading its input.",
             "# Each probe runs in a fresh temporary directory with cube.fe, two.fe (prints 'two loaded'),",
             "# q.cmd (prints 'inner q') and an empty directory sub/."]
    for probe in PROBES:
        name, program = probe[0], probe[1]
        if program is None:
            lines.append("")
            lines.append(name)
            continue
        after = probe[2] if len(probe) > 2 else A
        work = tempfile.mkdtemp(prefix="evolver-21aa-")
        try:
            shutil.copy(cube, os.path.join(work, "cube.fe"))
            with open(os.path.join(work, "two.fe"), "w", newline="\n") as f:
                f.write(TWO)
            with open(os.path.join(work, "q.cmd"), "w", newline="\n") as f:
                f.write('print "inner q"\n')
            os.mkdir(os.path.join(work, "sub"))
            with open(os.path.join(work, "p.cmd"), "w", newline="\n") as f:
                f.write(program)
            fixed = {"cube.fe", "two.fe", "q.cmd", "p.cmd", "sub"}
            stdin = 'read "p.cmd"\n' + after + "q\nq\n"
            try:
                r = subprocess.run([EXE, "-p1", "cube.fe"], input=stdin.encode(), cwd=work, env=ENV,
                                   capture_output=True, timeout=60)
                stdout, stderr, code = r.stdout, r.stderr, r.returncode
            except subprocess.TimeoutExpired as e:
                stdout, stderr, code = e.stdout or b"", e.stderr or b"", "timeout"
            out = clean_stdout(stdout.decode("latin-1"), program + after)
            err = [l.strip() for l in stderr.decode("latin-1").replace("\r\n", "\n").split("\n")
                   if "ERROR" in l or "WARNING" in l or (l.strip() and "Line" not in l and "Input line" not in l
                                                           and "source file" not in l and "syntax error" not in l)]
            files = []
            for dirpath, dirs, names in os.walk(work):
                for f in sorted(names):
                    rel = os.path.relpath(os.path.join(dirpath, f), work).replace("\\", "/")
                    if rel in fixed:
                        continue
                    data = open(os.path.join(dirpath, f), "rb").read()
                    shown = data if len(data) <= 80 else data[:60] + b"...(%d bytes)" % len(data)
                    files.append("%s=%r" % (rel, shown))
            if isinstance(code, int) and code >= 2**31:
                code = code - 2**32
            lines.append("%s: %s => exit %s | stdout %s | stderr %s | files %s" % (
                name, program.strip().replace("\n", " \\n "), code, " / ".join(out) or "-",
                " / ".join(e for e in err if e) or "-", ", ".join(files) or "-"))
        finally:
            shutil.rmtree(work, ignore_errors=True)
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "engine-rules.txt")
    with open(path, "w", newline="\n", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    print("wrote", path, len([p for p in PROBES if p[1] is not None]), "probes")


if __name__ == "__main__":
    main()
