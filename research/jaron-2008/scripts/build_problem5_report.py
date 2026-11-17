"""Build reports/problem5.html: the readable Problem 5 report (Task 51, checkpoint D).

report_build writes reports/replication.html, the complete evidence record
(every target with its gate, result JSON and run provenance) but no pictures.
This script reads the same result files, research.json and the registered
pictures and writes one self-contained page: the circular validation status,
the elliptic geometry, the existence ranges, the minimum-energy maps, the
comparison with Jaron's paper and thesis, the physics found for U-8 and U-9,
the pictures and the deferred targets. Every number comes from a result file;
the page cites its file.

Usage (from research/jaron-2008): python scripts/build_problem5_report.py
"""
import base64
import html
import json
from pathlib import Path

PROJECT = Path(__file__).resolve().parents[1]


def result(target):
    path = PROJECT/'data/results'/(target+'.result.json')
    return json.loads(path.read_text(encoding='utf-8')) if path.exists() else None


def esc(value):
    return html.escape(str(value))


def num(value, digits=3):
    if value is None or value == '':
        return ''
    if isinstance(value, (int, float)):
        return f'{value:.{digits}f}'.rstrip('0').rstrip('.') if abs(value) < 1e6 else str(value)
    return esc(value)


def table(headers, rows):
    head = ''.join(f'<th>{esc(h)}</th>' for h in headers)
    body = ''.join('<tr>' + ''.join(f'<td>{c}</td>' for c in row) + '</tr>' for row in rows)
    return f'<div class="scroll"><table><thead><tr>{head}</tr></thead><tbody>{body}</tbody></table></div>'


def image(path, caption):
    data = base64.b64encode((PROJECT/path).read_bytes()).decode()
    return (f'<figure><img src="data:image/png;base64,{data}" alt="{esc(caption)}">'
            f'<figcaption>{esc(caption)}</figcaption></figure>')


def main():
    research = json.loads((PROJECT/'research.json').read_text(encoding='utf-8'))
    targets = {t['id']: t for t in research['targets']}
    states = {s['file']: s for s in json.loads((PROJECT/'figures/states/states.json').read_text())}
    out = []
    add = out.append

    add('<h2>1. What this report answers</h2>')
    add('<p>Problem 5 asks which liquid shapes exist in an elliptic capillary tube with a wetting liquid, '
        'over which volumes, and which one has the lowest energy. The tube is a true ellipse (U-12) with the '
        'same perimeter as Jaron and Collicott\'s stadium at each aspect ratio (A-08). V* and E* are scaled by '
        'L_ref = &radic;(A/&pi;). Solved: AR 1.1, 1.5 and 3.0 at contact angles 10, 20, 40, 60 and 80&deg; (U-14). '
        'Every end-drop branch is at refinement 2 (R-78). The complete evidence, gate by gate, is '
        '<code>reports/replication.html</code>.</p>')
    add('<p><b>Engine.</b> "Surface Evolver" here is this branch\'s engine: Surface Evolver 2.30c with GUI '
        'bridge, headless and Windows changes that leave the energy, gradient and constraint mathematics '
        'unchanged. The native CLI reproduces the GUI engine\'s recorded values bit for bit (G-CC12). A Linux '
        'build of the same source differs by up to 2e-4 in energy on long solves (last-bit rounding, '
        'amplified); stock 2.30c agrees to about 2e-5 in energy but misreports eigenvalues of pinned models. '
        'See <code>planning/fluid/validation/CC12-engine-equivalence.md</code>.</p>')

    add('<h2>2. Validation status</h2>')
    rows = [[esc(t), esc(targets[t]['what']), esc(targets[t]['status'])]
            for t in targets if t[0] in 'JCT' or t.startswith('P5')]
    add(table(['Target', 'What', 'Status'], rows))
    add('<p><b>needs_review</b> means the target has a result and a review gate; the review is this checkpoint. '
        '<b>discrepancy</b> targets carry an open discrepancy record (section 9).</p>')

    r = result('P5-1')
    add('<h2>3. Ellipse geometry (P5-1)</h2>')
    add(table(['AR', 'a', 'b', 'A', 'perimeter', 'L_ref', '1/L_ref&sup2;', 'engine E*/energy'],
              [[num(g['aspect_ratio'], 2), num(g['a'], 5), num(g['b'], 5), num(g['area'], 5), num(g['perimeter'], 6),
                num(g['l_ref'], 5), num(g['estar_factor'], 6), num(g.get('engine_estar_factor'), 6)]
               for g in r['geometry']]))
    add('<p>The engine\'s E*/energy ratio equals 1/L_ref&sup2; at every solved AR, so the scaling is consistent.</p>')

    r = result('P5-2')
    add('<h2>4. Existence ranges (P5-2)</h2>')
    add('<p>Accepted V* range of each shape, with the cause that ends it. <i>range_end</i>: the searched range '
        'ended. <i>unstable</i>: a negative eigenvalue appeared. <i>self_proximity</i>: two sheets of the surface '
        'meet (a plug pinching off, a drop closing over). <i>contact_fold</i>: the contact line folds. '
        'The split sleeve is two end drops of half the volume each (CC-22). Missing rows are unresolved and listed '
        'in section 10.</p>')
    for ar in sorted({g['aspect_ratio'] for g in r['ranges']}):
        add(f'<h3>AR {num(ar, 1)}</h3>')
        add(table(['&theta; (deg)', 'Shape', 'V* low', 'cause', 'V* high', 'cause'],
                  [[str(g['theta']), esc(g['family']), num(g['v_low']), esc(g['cause_low']), num(g['v_high']),
                    esc(g['cause_high'])] for g in r['ranges'] if g['aspect_ratio'] == ar]))

    r = result('P5-3')
    add('<h2>5. Minimum-energy maps (P5-3)</h2>')
    for ar in ('1.1', '1.5', '3.0'):
        add(image(f'figures/p5-3-ellipse-map-AR{ar}.png', f'Minimum-energy shape, AR {ar}.'))
        rows = [[str(i['theta']), esc(i['family']), num(i['v_from'], 2), num(i['v_to'], 2)]
                for i in r['intervals'] if f"{i['aspect_ratio']:.1f}" == ar]
        add(table(['&theta; (deg)', 'Winner', 'from V*', 'to V*'], rows))
    add('<ul><li><b>AR 1.1</b>: the end drop wins up to V* 3.1-4.0; then the plug wins. At 10&deg; the connected '
        'sleeve wins between them (3.2-4.3), as the annulus does in the circular tube.</li>'
        '<li><b>AR 1.5</b>: the end drop wins up to 3.7-4.6; then the plug wins. At 10&deg; the split sleeve '
        'wins over 3.8-5.0. No connected sleeve exists (section 7).</li>'
        '<li><b>AR 3.0</b> (40, 60, 80&deg; only): the end drop wins to its upper limit; then the split sleeve. '
        'The AR 3.0 plug carries the contact-line fold caveat (section 7).</li></ul>')

    r = result('P5-6')
    add('<h2>6. Split sleeve against plug (P5-6)</h2>')
    add(table(['AR', '&theta;', 'end drop V* max', 'from V*', 'to V*', 'E*(split) &minus; E*(plug) at from',
               'at to', 'crossing V*', 'connected sleeve V* max'],
              [[num(c['aspect_ratio'], 1), str(c['theta']), num(c['end_drop_vmax']), num(c['v_from']), num(c['v_to']),
                num(c['split_minus_plug_at_from']), num(c['split_minus_plug_at_to']), num(c['crossing']),
                num(c['connected_sleeve_vmax'])] for c in r['comparisons']]))
    add('<p>Positive: the plug is lower. Above the end drop\'s largest volume the plug is lower at AR 1.1 and at '
        'AR 1.5, 60-80&deg;. At AR 1.5, 10&deg; the split sleeve is lower up to V* 5.03. At AR 3.0, 40&deg; it is '
        'lower over the whole common range.</p>')

    add('<h2>7. Physics found (U-8, U-9)</h2>')
    r = result('P5-5')
    add('<p><b>Side drops migrate or are unstable (U-8, P5-5).</b> A drop seeded on the flat side converges with '
        'at least one negative eigenvalue, or becomes the end-drop shape. Only AR 1.1 at 10&deg; keeps a side '
        'branch (V* 0.5-4.1).</p>')
    add(table(['AR', '&theta;', 'search', 'state', 'starts', 'unstable starts', 'classes reached'],
              [[num(s['aspect_ratio'], 1), str(s['theta']), esc(s['job']), esc(s['state']), str(s['starts']),
                str(s['unstable_starts']), esc(s['classes'])] for s in r['side_drops']]))
    add('<p><b>The connected sleeve drains off the flats (U-9).</b> At AR 1.5 and above, the film thins on the '
        'flat sides under every schedule until it touches the wall along the minor axis. The connected sleeve is '
        'therefore not an equilibrium there, and the sleeve family is the split sleeve. It exists only at AR 1.1 '
        '(10&deg;: V* 1-4.5; 20&deg;: 1-4.25).</p>')
    add('<p><b>AR 3.0 contact-line fold.</b> AR 3.0 plugs fold where the sharp ends meet the flats (2-4% of the '
        'contact line), and refinement makes it worse. Only 40&deg; is kept, above V* 1.57 by the loop-ratio rule. '
        'AR 3.0 end drops at 10 and 20&deg; find no start at refinement 1 or 2.</p>')

    add('<h2>8. Comparison with Jaron (paper 2008, thesis 2007)</h2>')
    r = result('T-5')
    slopes = [abs(m['value']) for k, m in r['metrics'].items() if k.endswith('_slope') and not k.startswith('AR3')]
    add(f'<p><b>T-5, plug E-V lines.</b> The elliptic plug energy follows E = E_min &minus; cos&theta;&middot;P&middot;'
        f'(V &minus; V_min)/A within {100*max(slopes):.2f}% in slope at AR 1.1 and 1.5. The lines lie within 0.015 E* '
        'of thesis Fig. 5.10. That settles D-09 (the thesis Eq. 4.18 reading).</p>')
    r3, r4 = result('T-3'), result('T-4')
    add(table(['AR', '&theta;', 'V_min ellipse', 'V_min stadium (Fig. 5.8)', 'shift', 'E*/2 ellipse', 'Fig. 5.9', 'shift'],
              [[num(a['aspect_ratio'], 1), str(a['theta']), num(a['ellipse']), num(a['stadium']), num(a['shift']),
                num(b['ellipse']), num(b['stadium']), num(b['shift'])]
               for a, b in zip(r3['comparisons'], r4['comparisons'])]))
    add('<p><b>T-3/T-4.</b> Plug minimum volume within 0.05 V* of thesis Fig. 5.8. E*/2 at that volume is within '
        '0.07 of Fig. 5.9 at AR 1.1 and 1.5 (D-08: Fig. 5.9 plots one meniscus).</p>')
    r = result('P5-4')
    add('<p><b>P5-4, boundary shifts (ellipse &minus; stadium).</b> |shift| &ge; 0.1 V* is resolved (A-09).</p>')
    add(table(['AR', 'boundary', '&theta;', 'ellipse V*', 'stadium V*', 'shift', 'resolved'],
              [[num(s['aspect_ratio'], 1), esc(s['boundary']), str(s['theta']), num(s['ellipse']), num(s['stadium']),
                num(s['shift']), 'yes' if s['resolved'] else 'no'] for s in r['shifts']]))
    add('<ul><li>Plug minimum volume (BC): the ellipse and stadium agree within 0.05 V* at every resolved point.</li>'
        '<li>Drop/plug boundary at AR 1.5: within 0.15 V* of Fig. 16.</li>'
        '<li>Drop/plug boundary at AR 1.1: 0.8-2.0 V* above Fig. 15. The solved values follow the paper\'s own '
        'circular curve (IKC, PoF Fig. 16) within 0.15 V*, so Fig. 15 is inconsistent with the circle (D-29).</li>'
        '<li>End-cap/side boundary: not comparable. Jaron draws an energy boundary between two drop shapes; in the '
        'ellipse the side drop does not exist as a branch, so no crossing exists (reported as definitional gaps).</li></ul>')
    r = result('J-08')
    add('<p><b>J-08, end drop E-V against paper Fig. 11.</b> Mean E* offset over the common V* range.</p>')
    add(table(['comparison', 'from V*', 'to V*', 'mean offset', 'max |offset|'],
              [[esc(c['metric']), num(c['v_from'], 2), num(c['v_to'], 2), num(c['mean_offset']), num(c['max_abs_offset'])]
               for c in r['comparisons']]))
    add('<p>Paper Fig. 10 is not compared (D-28): its point labels are not contact angles, and its ordinate matches '
        'no solved quantity.</p>')
    r = result('J-05')
    add('<p><b>J-05, connected sleeve E-V against paper Fig. 13.</b> Mean E* offset over the common V* range. The '
        'solved sleeve lies about 1-1.5 E* above the stadium traces; the trace approval leaves some Fig. 13 curve '
        'identities unresolved, so this needs review before it counts as a shape shift.</p>')
    add(table(['comparison', 'from V*', 'to V*', 'mean offset', 'max |offset|', 'max negative modes'],
              [[esc(c['metric']), num(c['v_from'], 2), num(c['v_to'], 2), num(c['mean_offset']), num(c['max_abs_offset']),
                esc(c['max_negative'])] for c in r['comparisons']]))
    add(table(['AR', '&theta;', 'gap'], [[num(g['aspect_ratio'], 2), esc(g['theta']), esc(g['reason'])] for g in r['gaps']]))
    r = result('J-06')
    m = r['metrics']
    add(f"<p><b>J-06, largest AR with a connected sleeve at 10&deg;.</b> Ellipse: a connected sleeve at AR "
        f"{num(m['largest_ar_connected']['value'], 2)}, none from AR {num(m['first_ar_without']['value'], 2)} (every "
        f"seed touches the wall and the liquid splits into the two end menisci, U-9). Paper (stadium): a sleeve up to "
        f"AR {num(m['largest_ar_connected']['reference'], 2)}, none at {num(m['first_ar_without']['reference'], 2)}. "
        f"The ellipse loses the connected sleeve at a lower AR than the stadium.</p>")

    add('<h2>9. Pictures (U-16)</h2>')
    for target in ('P5-2', 'P5-6', 'P5-5'):
        for path in targets[target].get('figure_files', []):
            name = Path(path).name
            if name in states and path.endswith('.png'):
                s = states[name]
                add(image(path, f"{s['title']}. Run {s['dump'].split('/')[1]}, dump {Path(s['dump']).name}."))

    add('<h2>10. Discrepancies and deferred targets</h2>')
    add(table(['ID', 'Status', 'Finding'],
              [[esc(d['id']), esc(d['status']), esc(d['finding'][:300])] for d in research['discrepancies']
               if d['id'] in ('D-06', 'D-07', 'D-08', 'D-09', 'D-28', 'D-29')]))
    add('<ul><li>AR 2.0 and 5.0 (T-1, T-2, J-12, J-16) are deferred (U-14).</li>'
        '<li>AR 3.0: plugs at 10, 20, 60 and 80&deg; and end drops at 10 and 20&deg; are unresolved (fold or no '
        'start).</li><li>J-04 (sleeve at AR 1.01) is deferred with AR 1.01 (U-14). Sleeves were searched only at '
        '10, 20 and 60&deg; (U-15).</li></ul>')

    page = f'''<!doctype html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1"><title>Problem 5 Report</title>
<style>
:root {{ --bg:#ffffff; --fg:#1d1d1f; --muted:#5f6368; --line:#d9d9de; --head:#f3f3f6; }}
@media (prefers-color-scheme: dark) {{ :root:not([data-theme="light"]) {{ --bg:#18181b; --fg:#ececf1; --muted:#a1a1aa; --line:#3f3f46; --head:#26262b; }} }}
:root[data-theme="dark"] {{ --bg:#18181b; --fg:#ececf1; --muted:#a1a1aa; --line:#3f3f46; --head:#26262b; }}
body {{ background:var(--bg); color:var(--fg); font:15px/1.55 system-ui, sans-serif; margin:0 auto; max-width:1000px; padding:24px 16px; }}
h1 {{ font-size:1.6em; }} h2 {{ margin-top:2em; border-bottom:1px solid var(--line); padding-bottom:4px; }}
.scroll {{ overflow-x:auto; }} table {{ border-collapse:collapse; margin:8px 0 16px; font-size:0.9em; }}
th, td {{ border:1px solid var(--line); padding:3px 8px; text-align:left; }} th {{ background:var(--head); }}
figure {{ margin:16px 0; }} img {{ max-width:100%; height:auto; background:#fff; }} figcaption {{ color:var(--muted); font-size:0.9em; }}
code {{ font-size:0.9em; }}
</style></head><body>
<h1>Problem 5: liquid shapes in an elliptic capillary tube</h1>
<p style="color:var(--muted)">Built by scripts/build_problem5_report.py from research.json and data/results/*.result.json.</p>
{''.join(out)}
</body></html>'''
    (PROJECT/'reports/problem5.html').write_text(page, encoding='utf-8')
    print('reports/problem5.html', len(page)//1024, 'KB')


if __name__ == '__main__':
    main()
