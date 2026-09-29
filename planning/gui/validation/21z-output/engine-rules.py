"""21z: measure output and flow commands on the native CLI.

Each probe writes one program p.cmd into a fresh temporary directory, reads it
into bin/evolver.exe with fe/cube.fe loaded, then runs the `after` commands
and `q q`.  One line per probe goes to engine-rules.txt: the program, the
exit code, the program's standard output (prompts, echoes and the version
banner removed), standard error (ERROR/WARNING lines) and every file the
program wrote.  Usage (repository root): py -3 planning/gui/validation/21z-output/engine-rules.py
"""
import os, subprocess, tempfile, shutil

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", "..", ".."))
EXE = os.path.join(ROOT, "bin", "evolver.exe")
ENV = dict(os.environ, EVOLVERPATH=os.path.join(ROOT, "fe") + ";" + os.path.join(ROOT, "doc"))

PROBES = [
    ("# output channels", None),
    ("errprintf", 'errprintf "B err %g\\n", 2.5\nerrprintf "B2 plain\\n"\nprint "x"\n'),
    ("stdout_stderr_order", 'errprintf "one\\n"\nprint "two"\nerrprintf "three\\n"\n'),
    ("binary_printf", 'binary_printf "%d", 65\nbinary_printf "%f", 1.5\nbinary_printf "%s", "ab"\nbinary_printf "abc"\n'),
    ("binary_pct", 'binary_printf "%%d", 65\n'),
    ("binary_unrecognized", 'binary_printf "%i", 65\n'),
    ("binary_string_of_number", 'binary_printf "%s", 65\n'),
    ("binary_arity", 'binary_printf "%d%d", 65\n'),
    ("printf_i", 'printf "%i|\\n", 65\n'),
    ("printf_sprintf_rest", 'printf "%s %d\\n", sprintf "a%d", 1, 2\n'),
    ("errprintf_sprintf", 'errprintf "%s|\\n", sprintf "a%d", 1\n'),
    ("errprintf_arity", 'errprintf "%d %d\\n", 1\n'),
    ("sprintf_statement", 'sprintf "abc %d", 3\n'),
    ("# redirection", None),
    ("append", 'print "D" >> "d.txt"\nprint "D2" >> "d.txt"\n'),
    ("overwrite", 'print "E" >>> "e.txt"\nprint "E2" >>> "e.txt"\n'),
    ("printf_append", 'printf "F %d\\n", 9 >> "f.txt"\n'),
    ("errprintf_append", 'errprintf "G %d\\n", 1 >> "g.txt"\n'),
    ("binary_append", 'binary_printf "%d", 66 >> "b.bin"\n'),
    ("string_targets", 'nm := "k"\nprint 3 >> nm\nprint 4 >> sprintf "k%d.txt", 2\n'),
    ("pipe", 'print "zz" | "sort > pp.txt"\nprint "after"\n'),
    ("block_redirect", '{ print 1; print 2 } >> "blk.txt"\n'),
    ("chained", 'print 1 >> "a.txt" >> "b.txt"\n'),
    ("number_append", 'print 1 >> 3\n'),
    ("number_overwrite", 'print 1 >>> 3\n'),
    ("number_pipe", 'print 1 | 3\n'),
    ("# eprint", None),
    ("eprint_statement", 'eprint 4\n'),
    ("eprint_print", 'print eprint 4\n'),
    ("eprint_assign", 'vv := eprint 4\nprint vv\n'),
    ("eprint_arithmetic", 'vv := eprint 4 + 1\nprint vv\n'),
    ("eprint_parenthesized", 'vv := (eprint 2)*3\n'),
    ("eprint_function", 'print sqrt(eprint 4)\n'),
    ("eprint_negated", 'print -eprint 3\n'),
    ("eprint_power", 'print eprint 2^3\n'),
    ("eprint_of_negative", 'print eprint -3\n'),
    ("eprint_twice", 'print eprint eprint 3\n'),
    ("eprint_string", 'print eprint "ab"\n'),
    ("eprint_aggregate", 'print sum(body, eprint 1)\n'),
    ("eprint_printf", 'printf "%g\\n", eprint 4\n'),
    ("eprint_errprintf", 'errprintf "%g\\n", eprint 4\n'),
    ("eprint_binary", 'binary_printf "%d", eprint 65\n'),
    ("eprint_array", 'define aa real[2]\naa[1] := eprint 5\nprint aa[1]\n'),
    ("eprint_return", 'function real ff(real bb) { return eprint bb }\nprint ff(2)\n'),
    ("eprint_call_argument", 'procedure pp(real aa) { print aa }\npp(eprint 6)\n'),
    ("eprint_function_argument", 'function real ff(real bb) { return bb*2 }\nprint ff(eprint 2)\n'),
    ("eprint_index", 'print vertex[eprint 1].x\n'),
    ("eprint_if", 'if eprint 3 > 2 then print "yes" else print "no"\n'),
    ("eprint_conditional", 'print (eprint 1) ? 2 : 3\n'),
    ("eprint_set", 'set vertex[1] x eprint 0.5\nprint vertex[1].x\n'),
    ("eprint_where", 'foreach vertex vv where eprint (id < 2) do print vv.id\n'),
    ("eprint_where_comparison", 'foreach vertex vv where eprint id < 2 do print vv.id\n'),
    ("eprint_while", 'ii := 0\nwhile eprint (ii < 2) do ii += 1\nprint ii\n'),
    ("eprint_repeat", '{ print "r" } eprint 2\n'),
    ("eprint_print_redirect", 'print eprint 7 >> "h.txt"\n'),
    ("eprint_printf_redirect", 'printf "%g\\n", eprint 4 >> "h.txt"\n'),
    ("# abort", None),
    ("abort_top", 'print "one"\nabort\nprint "two"\n'),
    ("abort_block", '{ print "one"; abort; print "two" }\nprint "three"\n'),
    ("abort_loop", 'ii := 0\nwhile ii < 5 do { ii += 1; if ii == 3 then abort; print ii }\nprint "after loop"\n'),
    ("abort_procedure", 'procedure pp() { print "in"; abort; print "not" }\npp()\nprint "after call"\n'),
    ("abort_command", 'cc := { print "c1"; abort; print "c2" }\ncc\nprint "after cmd"\n'),
    ("abort_foreach", 'foreach vertex vv where id < 4 do { print vv.id; if vv.id == 2 then abort }\nprint "after"\n'),
    ("abort_redirect", '{ print "r1"; abort; print "r2" } >> "ab.txt"\nprint "after redirect"\n'),
    ("abort_nested_read", 'print "outer1"\nread "q.cmd"\nprint "outer2"\n', 'print "after_read"\n',
     {"q.cmd": 'print "inner1"\nabort\nprint "inner2"\n'}),
    ("abort_definition_after", 'procedure pp() { abort }\npp()\nvv := 7\n', 'print vv\nprint "after_read"\n'),
    ("# quit", None),
    ("quit", 'print "one"\nquit\nprint "two"\n'),
    ("exit", 'print "one"\nexit\nprint "two"\n'),
    ("bye", 'print "one"\nbye\nprint "two"\n'),
    ("q", 'print "one"\nq\nprint "two"\n'),
    ("quit_block", '{ print "one"; quit; print "two" }\nprint "three"\n'),
    ("quit_procedure", 'procedure pp() { print "in"; quit; print "not" }\npp()\nprint "after call"\n'),
    ("quit_then_datafile", 'print "one"\nquit\ncube.fe\nprint "in file after reload"\n', 'print "master after"\n'),
]


def clean_stdout(text, program):
    echoed = {l.strip() for l in program.splitlines() if l.strip()}
    out = []
    # fe/cube.fe's read section ends with the gogo2 definition's "more> }".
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
    cube = os.path.join(ROOT, "fe", "cube.fe")
    lines = ["# 21z output and flow commands measured on the native CLI (bin/evolver.exe, fe/cube.fe).",
             "# program => exit code | stdout | stderr errors | files written.  after_read is the master's",
             "# own print after the read, so its absence means the CLI stopped reading its input."]
    for probe in PROBES:
        name, program = probe[0], probe[1]
        if program is None:
            lines.append("")
            lines.append(name)
            continue
        after = probe[2] if len(probe) > 2 else 'print "after_read"\n'
        extra = probe[3] if len(probe) > 3 else {}
        work = tempfile.mkdtemp(prefix="evolver-21z-")
        try:
            shutil.copy(cube, os.path.join(work, "cube.fe"))
            with open(os.path.join(work, "p.cmd"), "w", newline="\n") as f:
                f.write(program)
            for k, v in extra.items():
                with open(os.path.join(work, k), "w", newline="\n") as f:
                    f.write(v)
            stdin = 'read "p.cmd"\n' + after + "q\nq\n"
            r = subprocess.run([EXE, "-p1", "cube.fe"], input=stdin.encode(), cwd=work, env=ENV,
                               capture_output=True, timeout=120)
            out = clean_stdout(r.stdout.decode("latin-1"), program + after)
            err = [l.strip() for l in r.stderr.decode("latin-1").replace("\r\n", "\n").split("\n")
                   if "ERROR" in l or "WARNING" in l or (l.strip() and "Line" not in l and "Input line" not in l
                                                           and "source file" not in l and "syntax error" not in l)]
            files = []
            for f in sorted(os.listdir(work)):
                if f not in ("cube.fe", "p.cmd") and f not in extra:
                    files.append("%s=%r" % (f, open(os.path.join(work, f), "rb").read()))
            code = r.returncode if r.returncode < 2**31 else r.returncode - 2**32
            lines.append("%s: %s => exit %d | stdout %s | stderr %s | files %s" % (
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
