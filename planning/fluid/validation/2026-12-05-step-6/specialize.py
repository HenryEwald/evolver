#!/usr/bin/env python3
"""Independent R3 specializer for a generated Design datafile (plan step 6).

Reads a generated .fe and writes a variant whose gravity_ facet integrals and
gravity_wall_ edge integrals have gx, gy, gz substituted by their declared
values and simplified with sympy (the Bond parameter stays symbolic), and whose
tension_update_/update_tension_ facet integrals are removed. With --zero, the
gravity_ and gravity_wall_ instances are removed instead of specialized (valid
only when every bond_ parameter is 0). Nothing else changes, so the variant
loads on the identical mesh. This is the CLI reference the C++ generator is
checked against; it is not used by the application.

  python3 specialize.py in.fe out.fe [--zero] [--keep-tension] [--textual]

--textual substitutes the values without simplifying.
"""
import re, sys
import sympy as sp
from sympy.printing.str import StrPrinter

class P(StrPrinter):
    def _print_Rational(self, e):
        return repr(float(e)) if e.q != 1 else str(e.p)
    def _print_Float(self, e):
        return repr(float(e))
    def _print_Pow(self, e, rational=False):
        b, x = e.as_base_exp()
        if x == sp.Rational(1, 2):
            return "sqrt(%s)" % self._print(b)
        if x == -1:
            return "1/(%s)" % self._print(b)
        return "(%s)^(%s)" % (self._print(b), self._print(x))

NUM = re.compile(r'(?<![A-Za-z_0-9.])(\d+\.\d*(?:[eE][-+]?\d+)?|\d+[eE][-+]?\d+|\d+\.?)')

def to_sympy(text, values):
    t = NUM.sub(lambda m: "Rational('%s')" % m.group(1), text).replace('^', '**')
    names = set(re.findall(r'[A-Za-z_][A-Za-z_0-9]*', t)) - {'Rational'}
    loc = {n: sp.Symbol(n) for n in names}
    for f in ('maximum', 'minimum'):
        loc[f] = sp.Function(f)
    loc.update({'sqrt': sp.sqrt, 'cos': sp.cos, 'sin': sp.sin, 'pi': sp.pi, 'Rational': sp.Rational})
    e = eval(t, {'__builtins__': {}}, loc)
    return e.subs({sp.Symbol(k): v for k, v in values.items()})

def main():
    src, dst = sys.argv[1], sys.argv[2]
    zero = '--zero' in sys.argv
    keep_tension = '--keep-tension' in sys.argv
    textual = '--textual' in sys.argv
    lines = open(src).read().split('\n')
    values = {}
    for l in lines:
        m = re.match(r'parameter (gx|gy|gz) = (\S+)', l)
        if m:
            values[m.group(1)] = sp.Rational(m.group(2))
    bonds = {m.group(1): float(m.group(2)) for l in lines for m in [re.match(r'parameter (bond_\S+) = (\S+)', l)] if m}
    if zero and any(v != 0 for v in bonds.values()):
        sys.exit('--zero needs every bond_ parameter to be 0: %s' % bonds)
    drop = set()          # instance names removed from elements
    out, i = [], 0
    while i < len(lines):
        l = lines[i]
        m = re.match(r'method_instance (\S+) method (\S+)', l)
        if m:
            name, method = m.group(1), m.group(2)
            grav = (name.startswith('gravity_wall_') or (name.startswith('gravity_') and method == 'facet_vector_integral'))
            tens = method == 'facet_scalar_integral' and (name.startswith('tension_update_') or name.startswith('update_tension_'))
            j = i + 1
            while j < len(lines) and not lines[j].startswith(('method_instance', 'quantity')) and lines[j].strip():
                j += 1
            block = lines[i:j]
            if (grav and zero) or (tens and not keep_tension):
                drop.add(name)
                i = j; continue
            if grav:
                body = [block[0]]
                for b in block[1:]:
                    q = re.match(r'(q[123]): (.*)$', b)
                    if q:
                        try:
                            if textual: raise SyntaxError
                            e = sp.simplify(to_sympy(q.group(2), values)) if len(q.group(2)) < 400 else to_sympy(q.group(2), values)
                            t = P().doprint(e)
                        except SyntaxError:
                            # Conditional (?:) integrands: substitute the values textually.
                            t = q.group(2)
                            for k, v in values.items():
                                t = re.sub(r'\b%s\b' % k, '(%s)' % v, t)
                        b = '%s: %s' % (q.group(1), t)
                    body.append(b)
                out += body; i = j; continue
        m = re.match(r'quantity (\S+) .*method (\S+)', l)
        if m and m.group(2) in drop:
            i += 1
            while i < len(lines) and re.match(r'\s+method ', lines[i]):
                i += 1          # continuation lines (negated twins)
            continue
        if drop and ('method ' in l):
            for n in drop:
                l = re.sub(r'  method %s(?=\s)' % re.escape(n), '', l)
        out.append(l); i += 1
    open(dst, 'w').write('\n'.join(out))
    print('specialized', src, '->', dst, 'dropped', sorted(drop))

main()
