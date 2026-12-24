"""Commands of any length: py -3 scripts/long-line-check.py <evolver>

Runs lines around and far beyond the size of the input buffers from the
keyboard, from -f, from `read` and as continuation lines, with each line ending.
"""
import os, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

exe = os.path.abspath(sys.argv[1])
root = Path(__file__).resolve().parent.parent
MODEL = 'vertices\n1 0 0 0\n2 1 0 0\n3 0 1 0\nedges\n1 1 2\n2 2 3\n3 3 1\nfaces\n1 1 2 3\n'
# The first part of a typed line is 200 bytes, the others are 1000 or 200.
LENGTHS = [150, *range(194, 204), *range(392, 402), *range(990, 1004), *range(1194, 1202), 5000, 40000]
bad = []
count = 0

def check(name, good, detail=''):
    global count
    count += 1
    if not good:
        bad.append(name)
        print('FAIL', name, detail[-300:].replace('\n', ' | '))

def run(folder, text, *args):
    p = subprocess.run([exe, *args, 'm.fe'], input=text, capture_output=True, timeout=50, cwd=folder,
                       env={**os.environ, 'EVOLVERPATH': str(folder)})
    return (p.stdout + p.stderr).decode('latin1')

def command(length, tag):
    """A command of exactly this length. It prints the tag and the number of
    ones in its sum, so a lost or doubled character shows in the output."""
    head = f'printf "{tag}=%d.\\n",'
    ones, pad = divmod(length - len(head) + 1, 2)
    text = head + '+'.join('1' * ones) + ' ' * pad
    assert len(text) == length
    return text, f'{tag}={ones}.'

def lengths(job):
    source, eol = job
    failures = []
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        (d / 'm.fe').write_text(MODEL)
        cases = [command(n, f't{n}') for n in LENGTHS]
        if source == 'continued':
            # The long line follows a short one inside braces.
            lines = [x for text, _ in cases for x in ('{', text, '}')]
        elif source == 'spliced':
            lines = []
            for text, _ in cases:
                at = text.index(',') + 1
                lines += [text[:at] + ' \\', text[at:]]
        else:
            lines = [text for text, _ in cases]
        body = eol.join(lines)
        if source == 'file':
            (d / 'c.cmd').write_bytes((body + eol + 'q' + eol + 'q' + eol).encode())
            out = run(d, b'q\nq\n', '-f', 'c.cmd')
        elif source == 'read':
            # The last line ends with the file, not with a newline.
            (d / 'c.cmd').write_bytes(body.encode())
            out = run(d, b'read "c.cmd"\nq\nq\n')
        else:
            out = run(d, (body + eol + 'q' + eol + 'q' + eol).encode())
        for n, (_, want) in zip(LENGTHS, cases):
            if out.count(want) != 1:
                failures.append((n, out))
        if 'rror' in out:
            failures.append(('error text', out[out.index('rror') - 200:][:300]))
        if '\x01' in out:
            failures.append(('mark in output', ''))
    return source, repr(eol), failures

def last_line(n):
    """The last line of a command file ends without a newline."""
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        (d / 'm.fe').write_text(MODEL)
        text, want = command(n, 'last')
        (d / 'c.cmd').write_bytes(text.encode())
        out = run(d, b'read "c.cmd"\nprint 7123+1\nq\nq\n')
        return n, out.count(want) == 1 and '7124' in out, out

jobs = [(s, e) for s in ('typed', 'file', 'read', 'continued', 'spliced') for e in ('\n', '\r\n', '\r')]
with ThreadPoolExecutor(6) as pool:
    for source, eol, failures in pool.map(lengths, jobs):
        check(f'{source} {eol}', not failures, str([f[0] for f in failures]) + str(failures[:1]))
    for n, good, out in pool.map(last_line, (197, 198, 199, 200, 396)):
        check(f'last line {n}', good, out)

with tempfile.TemporaryDirectory() as d:
    d = Path(d)
    (d / 'm.fe').write_text(MODEL)
    text, want = command(700, 'hist')
    out = run(d, f'{text}\n!!\nhistory\nq\nq\n'.encode())
    check('history repeats a long command', out.count(want) == 2, out)
    check('history lists a long command', out.count(text) >= 2, out)
    many = [command(30000, f'm{i}')[0] for i in range(12)]
    out = run(d, ('\n'.join(many) + '\n!!\nhistory\nq\nq\n').encode())
    check('history drops whole commands', out.count(command(30000, 'm11')[1]) == 2 and out.count('printf "m11=') >= 2
          and out.count('printf "m0=') == 0, out)
    text, want = command(120000, 'big')
    out = run(d, f'print 6123+1\n{text}\nhistory\nq\nq\n'.encode())
    check('a command too long for the history runs', out.count(want) == 1 and 'too long to save' in out, out)
    text, want = command(900, 'key')
    out = run(d, f'keylogfile "k.txt"\nlogfile "l.txt"\n{text}\nkeylogfile off\nlogfile off\nq\nq\n'.encode())
    for name in ('k.txt', 'l.txt'):
        log = (d / name).read_text('latin1')
        check(f'{name} holds the command on one line', text.rstrip() in log and '\x01' not in log, log)
    out = run(d, ('text1 := "' + 'ab ' * 1000 + '"\nprint sizeof(text1)\nq\nq\n').encode())
    check('a long string keeps its blanks', '3000' in out, out)

print(f'{count - len(bad)}/{count} checks passed')
sys.exit(bool(bad))
