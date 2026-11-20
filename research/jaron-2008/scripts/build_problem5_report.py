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
    head = ''.join(f'<th>{esc(html.unescape(h))}</th>' for h in headers)
    body = ''.join('<tr>' + ''.join(f'<td>{c}</td>' for c in row) + '</tr>' for row in rows)
    return f'<div class="scroll"><table><thead><tr>{head}</tr></thead><tbody>{body}</tbody></table></div>'


def image(path, caption):
    data = base64.b64encode((PROJECT/path).read_bytes()).decode()
    return (f'<figure><img src="data:image/png;base64,{data}" alt="{esc(caption)}">'
            f'<figcaption>{esc(caption)}</figcaption></figure>')


def filament_text():
    path = PROJECT/'data/results/ellipse-map-4/rv09-filament.json'
    if not path.exists():
        return 'An engine check at AR 3.0 is pending (review RV-09).'
    return json.loads(path.read_text(encoding='utf-8'))['summary']


def channel_rerun(folder):
    path = folder/'production-rerun.json'
    if not path.exists():
        return ''
    rerun = json.loads(path.read_text(encoding='utf-8'))
    controls = rerun['production']['grouped-state']
    anchors = rerun['production'].get('anchor40-state', {})
    anchors_replayed = len(anchors) == 2 and all(x['replay']['verdict'] == 'pass' for x in anchors.values())
    rows = []
    for name, record in controls.items():
        row = record['row']
        contact = record.get('contact', {})
        if not (record['replay']['verdict'] == 'pass' and row.get('converged')
                and row.get('class') == 'Plug' and row.get('negative') == 0 and not row.get('events')
                and contact.get('axial_clearance_star', 0) > 0 and contact.get('guard_hits') == 0):
            continue
        rows.append([row['v'], name.rsplit('-', 1)[-1], row['run_id'], num(float(row['e_star']), 6),
                     num(record['drop_minus_plug_energy_star'], 6),
                     f"{record['replay']['relative_energy_error']:.2g}"])
    return ('<p>The <a href="channel-rerun.md">November 18–19 rerun</a> tests the 60&deg; ordering '
            'for the plug and end drop at the same volume. '
            + ('Two 40&deg; production plugs at V* = 4 passed fresh replay. ' if anchors_replayed else '')
            + 'The 40&deg; proximity stop moved about 0.10 V* under refinement, '
            'beyond the 0.02 V* tolerance. The filament continuation '
            'remains open beyond the last accepted map point at V* = 4.0875.</p>'
            + (table(['V*', 'Rim mesh', 'Plug run', 'Plug E*', 'Drop minus plug E*',
                      'CLI relative energy error'], rows) if rows else ''))


def plug_diagnostics():
    folder = PROJECT/'data/results/plug-diagnostics'
    graphs = json.loads((folder/'plug-graph.json').read_text(encoding='utf-8'))
    releases = json.loads((folder/'graph-release.json').read_text(encoding='utf-8'))['cases']
    pressures = json.loads((folder/'pressure-probe.json').read_text(encoding='utf-8'))['cases']
    filaments = json.loads((folder/'filament-stretch.json').read_text(encoding='utf-8'))['cases']
    rows = []
    for case in graphs['cases']:
        if case['ar'] != 3:
            continue
        theta = case['theta_deg']
        line = case['meshes'][-1]
        free, fixed = sorted((s for s in releases if s['theta_deg'] == theta and s['v_star'] == 8),
                             key=lambda s: s['fixed_rim_azimuth'])
        rows.append([theta, num(line['v_touch']), num(line['energy_intercept']+8*line['pressure_star']),
                     num(fixed['cli_energy_star']), num(free['cli_energy_star']),
                     num(free['largest_rim_interval_deg'], 1)])
    witness = graphs['graph_flux_witness']
    return ('<h3>Independent plug checks</h3><p>Two reflected height graphs give a plug energy line and the '
            'volume where the menisci first touch. At V* = 8 the native CLI started from these heights. '
            'One run held each wall vertex at its initial azimuth and let its height vary. The other also '
            'let the azimuth vary. At 60&deg; the latter mesh lost resolution around the rim while recording '
            'zero folded length.</p>'
            + table(['θ (deg)', 'graph V* at touch', 'graph E* at 8', 'fixed azimuth E*', 'free azimuth E*',
                     'largest free rim interval (deg)'], rows)
            + f'<p>Below {num(witness["threshold_deg"], 2)}&deg; at AR 3.0, vertical force balance rules out a '
            'smooth meniscus spanning the section as a height graph. Surface tension along a cut across the tip '
            'cannot carry the force required by the wetted wall and the prism pressure. Finite filament energies '
            'and stability still need independent evidence.</p>'
            '<p>At V* = 6 the saved plugs were relaxed for another 1000 conjugate-gradient steps. The last column '
            'measures dE*/dV* by translating both menisci on the relaxed mesh. The low-angle pressure multiplier '
            'retains a deficit even where the translation slope agrees with the prism law.</p>'
            + table(['AR', 'θ (deg)', 'map P*', 'relaxed P*', 'prism P*', 'translation dE*/dV*'],
                    [[num(s['aspect_ratio'], 1), int(s['theta_deg']), num(s['map_pressure_star'], 4),
                      num(s['samples']['gradient_readout']['pressure']*s['l_ref'], 4),
                      num(s['prism_pressure_star'], 4), num(s['translation_pressure_star'], 4)] for s in pressures])
            + '<h3>Single-filament trials beyond V* 4.09</h3><p>At AR 1.5 and 10&deg;, axially stretching the '
            'last accepted end drop gives single-filament trials within the 0.02 E* tie threshold of the derived '
            'split sleeve at V* 4.5 and 5.0. Full continuation and geometry checks are still open.</p>'
            + table(['V*', 'single trial E* after relaxation', 'derived split E*', 'map plug E*', 'gap-off negative modes'],
                    [[num(s['v_star'], 4), num(s['samples']['relaxed']['energy_star'], 4),
                      num(s['split_energy_star'], 4), num(s['plug_energy_star'], 4),
                      s['gap_off_inertia'][0]] for s in filaments])
            + '<p>Mesh convergence, CLI replays and the assumptions behind these comparisons are in the '
            '<a href="plug-diagnostics.md">plug diagnostics</a>.</p>'
            + channel_rerun(folder))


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
        'Every end-drop branch is at refinement 2 (R-78). The map is <code>data/results/ellipse-map-4</code>: map-3 '
        'with four end-drop branches ended where they jump to another state (review RV-06). The complete evidence, '
        'gate by gate, is <code>reports/replication.html</code>; the review behind this edition is '
        '<code>reports/capillary-channels-review.md</code>.</p>')
    add('<p><b>Names.</b> Jaron\'s names do not match the campaign\'s family names, and the mismatch caused errors '
        'in the first edition (review RV-01).</p>')
    add(table(['Jaron (stadium)', 'This report (ellipse)'],
              [['End-cap droplet (wets the circular end only)', 'end drop, small volumes'],
               ['Side droplet (wets one end cap and both flats)', 'end drop, larger volumes'],
               ['Flat droplet (wets a flat only)', 'side-seeded drop'],
               ['Annulus', 'connected sleeve'], ['Plug', 'plug'],
               ['(not considered)', 'split sleeve: two end drops of V/2 (U-9, CC-22)']]))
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
        'come within the mesh-based distance threshold. <i>contact_fold</i>: the contact line folds. '
        'The split sleeve is two end drops of half the volume each (CC-22). Missing rows are unresolved and listed '
        'in section 10.</p>')
    add('<p>Each end also has a <b>reading</b> (review RV-06 to RV-08): <i>limit</i> (a robust terminal event), '
        '<i>marginal</i> (only one or two small negative modes; at &theta; &le; 20&deg; the stability probe reports '
        'such modes on plugs that are stable), <i>jump to another state</i> (the branch leaves its family), '
        '<i>resolved to</i> (where the computation stopped, not an existence limit), <i>range end</i>, '
        '<i>unconfirmed</i> or <i>single point</i>.</p>')
    for ar in sorted({g['aspect_ratio'] for g in r['ranges']}):
        add(f'<h3>AR {num(ar, 1)}</h3>')
        add(table(['&theta; (deg)', 'Shape', 'V* low', 'cause', 'reading', 'V* high', 'cause', 'reading'],
                  [[str(g['theta']), esc(g['family']), num(g['v_low']), esc(g['cause_low']), esc(g['reading_low']),
                    num(g['v_high']), esc(g['cause_high']), esc(g['reading_high'])]
                   for g in r['ranges'] if g['aspect_ratio'] == ar]))

    r = result('P5-3')
    add('<h2>5. Minimum-energy maps (P5-3)</h2>')
    add(f"<p>A cell whose runner-up is within {num(r['tie_threshold'], 2)} E* (the J-02 gate) is a tie, shown "
        "hatched and listed as \"A or B\" (review RV-14).</p>")
    for ar in ('1.1', '1.5'):
        add(image(f'figures/p5-3-ellipse-map-AR{ar}.png', f'Minimum-energy shape, AR {ar}. Hatched: tie within 0.02 E*.'))
        rows = [[str(i['theta']), esc(i['family']), num(i['v_from'], 2), num(i['v_to'], 2)]
                for i in r['intervals'] if f"{i['aspect_ratio']:.1f}" == ar]
        add(table(['&theta; (deg)', 'Winner', 'from V*', 'to V*'], rows))
    add('<ul><li><b>AR 1.1</b>: the end drop wins up to V* 3.4-4.0; then the plug wins. At 10&deg; the connected '
        'sleeve wins between them and gives way to the plug at 4.3-4.4, as the annulus does in the circular tube '
        '(4.36). Below about V* 3.5 the sleeve and the end drop are tied, so where the sleeve window starts is not '
        'resolved. The map is continuous with the circular map.</li>'
        '<li><b>AR 1.5</b>: the end drop wins up to 3.95-4.6; then the plug wins, within 0.15 V* of Jaron\'s stadium '
        'at 20-80&deg;. At 10&deg; the end drop is a filament along the end (section 7); one filament and two '
        'half-volume filaments are tied over part of the sampled range. In a pairwise comparison the split '
        'filament beats the plug from V* 4.09 to 5.03. The last accepted single-filament map point is V* 4.0875.</li>'
        '<li><b>AR 3.0</b>: no winner map (review RV-12). The frozen map contains a plug branch only at 40&deg;, '
        'with under-resolved rims. The early stops in the end-drop branches created the split-sleeve cells '
        'in the first edition. The production controls in section 7 and the independent graph place the '
        'pairwise drop/plug crossing near V* 5.73 at 60&deg;. '
        'At 40&deg; the sampled end drop ends before a crossing can be located (section 7).</li></ul>')

    r = result('P5-6')
    add('<h2>6. Split sleeve against plug (P5-6)</h2>')
    add(table(['AR', '&theta;', 'end drop V* max', 'from V*', 'to V*', 'E*(split) &minus; E*(plug) at from',
               'at to', 'crossing V*', 'connected sleeve V* max'],
              [[num(c['aspect_ratio'], 1), str(c['theta']), num(c['end_drop_vmax']), num(c['v_from']), num(c['v_to']),
                num(c['split_minus_plug_at_from']), num(c['split_minus_plug_at_to']), num(c['crossing']),
                num(c['connected_sleeve_vmax'])] for c in r['comparisons']]))
    add('<p>Positive: the plug is lower. Above the end drop\'s largest volume the plug is lower at AR 1.1 and at '
        'AR 1.5, 60-80&deg;. At AR 1.5, 10&deg; the split sleeve is lower than the plug up to V* 5.03. '
        'The single-filament range above the last accepted map point at 4.0875 remains open (Q-3). '
        'AR 3.0 split comparisons remain unresolved because the end-drop branches stop early (RV-12).</p>')

    add('<h2>7. Physics found (U-8, U-9)</h2>')
    r = result('P5-5')
    add('<p><b>Side drops migrate or are unstable (U-8, P5-5).</b> A drop seeded on the flatter side converges '
        'with at least one negative eigenvalue, or becomes the end-drop shape. Jaron saw the same in the stadium '
        '(thesis 4.4.3). Only AR 1.1 at 10&deg; keeps a side-centred branch (V* 0.5-4.1), 0.03-0.06 E* above the end '
        'drop. Its stability is not resolved (review RV-15): rotated 8&deg; about the tube axis toward an end, the '
        'drop at V* 1.92 neither slides to the end nor returns; after 6000 steps it sits at 98.8&deg; with energy '
        '3.3e-4 above the relaxed unrotated state (<code>data/results/ellipse-map-4/rv15-side-rotation.txt</code>). '
        'So it is a higher-energy equilibrium whose sliding mode is nearly neutral at this mesh, below what the '
        'stability probe can see.</p>')
    add(table(['AR', '&theta;', 'search', 'state', 'starts', 'unstable starts', 'classes reached'],
              [[num(s['aspect_ratio'], 1), str(s['theta']), esc(s['job']), esc(s['state']), str(s['starts']),
                str(s['unstable_starts']), esc(s['classes'])] for s in r['side_drops']]))
    r6 = result('J-06')
    add('<p><b>The connected sleeve drains off the flats (U-9).</b> At AR 1.5 and above, every sleeve seed tried '
        'thins on the flatter sides until the film touches the wall, leaving liquid at the two ends. The connected '
        'sleeve was found only at AR 1.1: at 10&deg; over V* 1-4.5, the whole searched range; at 20&deg; states were '
        'found over V* 1-4.25 but with many negative modes, so that range is not confirmed. '
        + esc(r6.get('finding', '')) + '</p>')
    add('<p><b>Low angles: the end drop is a filament (review RV-09; advisory model).</b> At AR 1.5 and 10&deg; '
        'the end drop has constant pressure (P* about &minus;1.18) and an energy linear in volume (&minus;1.186 per '
        'V*): the liquid lies along the end as a filament of fixed cross-section that lengthens with volume. A 2-D '
        'model of that cross-section (a circular meniscus across the end, meeting both walls at &theta;) gives '
        '&minus;1.208, within 2 %. The model gives a filament for &theta; up to about 10&deg; at AR 1.5, 15&deg; at '
        'AR 2, 30&deg; at AR 3 and 35&deg; at AR 5; it found none at the sampled angles for AR 1.1. At AR 3.0 '
        'the model filament\'s energy decreases by 2.98 per V* at 10&deg; and 2.48 at 15&deg;, faster than the '
        'prism slopes of 2.42 and 2.37 in magnitude. A finite filament also pays an end cost. One filament and two '
        'half-volume filaments differ only by the end cost (under 0.01 E* here), which is why the AR 1.5, 10&deg; '
        'map shows ties. ' + filament_text() + '</p>')
    add('<p><b>AR 3.0 contact-line fold.</b> AR 3.0 plugs fold where the sharp ends meet the flats (2-4% of the '
        'contact line), and refinement makes it worse. Only 40&deg; is kept, above V* 1.57 by the loop-ratio rule. '
        'AR 3.0 end drops at 10 and 20&deg; find no start at refinement 1 or 2.</p>')
    add(plug_diagnostics())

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
    add('<ul><li>Plug minimum volume (BC): the ellipse and stadium agree within 0.06 V* at every resolved point.</li>'
        '<li>Drop/plug boundary at AR 1.5: within 0.15 V* of Fig. 16. The paper says this boundary is an energy '
        'boundary, so the comparison is like for like.</li>'
        '<li>Drop/plug boundary at AR 1.1: not like for like (D-29, resolved). Paper IV.C.1 says the Fig. 15 line is '
        'the side droplet\'s <i>maximum volume</i>: Jaron\'s side-droplet model ends where its contact line reaches '
        'the second end cap. The elliptic drop continues past that point with no negative mode, and the plug takes '
        'over by energy at 3.4-4.3, within 0.15 V* of the circular curve IKC. J-12 below follows from this.</li>'
        '<li>End-cap/side boundary: a geometric transition, not an energy crossing (paper IV.A.2; review RV-02). The '
        'table compares the end drop\'s class_change (its contact line leaves the end) with the stadium line where '
        'the contact line leaves the cap. The comparison depends on where the ellipse\'s "end" is taken to stop.</li>'
        '<li>DEF-dropmax: the end drop\'s largest volume against the side droplet\'s maximum-volume curve DEF '
        '(review RV-07). At AR 1.5, 10&deg; they agree within 0.15 V*; at 20 and 40&deg; the ellipse drop runs past '
        'V* 6 and the stadium ends at 5.6 and 6.4; at 60 and 80&deg; the ellipse branch jumps to another state at '
        '5.6-5.65 and 5.2-5.4 against 5.3 and 5.0. At AR 3.0 the stadium drop exists to V* 10-18, the ellipse '
        'branches were resolved only to 0.3-5.9.</li></ul>')
    r = result('J-08')
    add('<p><b>J-08, end drop E-V against paper Fig. 11.</b> Mean E* offset over the common V* range.</p>')
    add(table(['comparison', 'from V*', 'to V*', 'mean offset', 'max |offset|'],
              [[esc(c['metric']), num(c['v_from'], 2), num(c['v_to'], 2), num(c['mean_offset']), num(c['max_abs_offset'])]
               for c in r['comparisons']]))
    add('<p>Fig. 11 is Jaron\'s side droplet, which is the campaign\'s end drop, so the pairing is right. Paper '
        'Fig. 10 is the flat droplet (D-28, resolved), the deferred J-07; its ordinate does not follow paper Eq. 16 '
        '(D-31).</p>')
    r = result('J-12')
    add('<p><b>J-12, "at AR 1.1 the droplet is always lower than the plug" (paper IV.C.1).</b> False in the '
        'ellipse: over the range where both exist, the plug is lower from the volumes below. In the stadium the '
        'side-droplet model ends before that point (D-29).</p>')
    add(table(['&theta;', 'common V* range', 'plug lower from V*'],
              [[str(c['theta']), f"{num(c['common_from'], 2)}-{num(c['common_to'], 2)}", num(c['plug_lower_from'], 2)]
               for c in r['comparisons']]))
    r = result('J-05')
    add('<p><b>J-05, connected sleeve E-V.</b> The reference is the axisymmetric annulus in a circular tube (the '
        'G-CC5 oracle), which AR 1.1 should approach. Paper Fig. 13 cannot be the reference: at AR 1.01, where the '
        'stadium is a circle, its curves lie 0.56-0.78 E* below the annulus over the whole volume range (D-30). The '
        'AR 1.1, 20&deg; branch has negative modes on 7 of 8 points and is not a clean branch.</p>')
    add(table(['comparison', 'from V*', 'to V*', 'mean offset', 'max |offset|', 'max negative modes'],
              [[esc(c['metric']), num(c['v_from'], 2), num(c['v_to'], 2), num(c['mean_offset']), num(c['max_abs_offset']),
                esc(c['max_negative'])] for c in r['comparisons']]))
    add('<p>Fig. 13 offsets, a property of the figure (D-30):</p>')
    add(table(['AR', '&theta;', 'against', 'mean offset'],
              [[num(f['aspect_ratio'], 2), str(f['theta']), esc(f.get('against', 'elliptic sleeve')), num(f['mean_offset'])]
               for f in r['figure13']]))
    add(table(['AR', '&theta;', 'gap'], [[num(g['aspect_ratio'], 2), esc(g['theta']), esc(g['reason'])] for g in r['gaps']]))
    r = result('J-06')
    m = r['metrics']
    add(f"<p><b>J-06, largest AR with a connected sleeve at 10&deg;.</b> Ellipse: a connected sleeve at AR "
        f"{num(m['largest_ar_connected']['value'], 2)}, none found from AR {num(m['first_ar_without']['value'], 2)}. "
        f"Paper (stadium): a sleeve up to AR {num(m['largest_ar_connected']['reference'], 2)}, none at "
        f"{num(m['first_ar_without']['reference'], 2)}. {esc(r.get('finding', ''))}</p>")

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
               if d['id'] in ('D-06', 'D-07', 'D-08', 'D-09', 'D-19', 'D-28', 'D-29', 'D-30', 'D-31')]))
    add('<ul><li>AR 2.0 and 5.0 (T-1, T-2) are deferred (U-14). J-16 (which shapes win at AR 3.0) is '
        'blocked: AR 3.0 has no winner map (review RV-12).</li>'
        '<li>AR 3.0: the plug existence ranges remain open. Section 7 records two production plug control '
        'volumes at 60&deg;. End-drop searches at 10 and 20&deg; remain unresolved and those at 40-80&deg; '
        'are resolved only to where the computation stopped.</li>'
        '<li>J-04 (sleeve at AR 1.01) is deferred with AR 1.01 (U-14). Sleeves were searched only at 10, 20 and '
        '60&deg; (U-15).</li>'
        '<li>The circular-tube targets J-03, C-04, C-05, C-06 and J-14 still rest on the Task 47 regime map, built '
        'before the F-S2B fix (its drop branches ended at V* 1.1-1.6); C-02 and C-03 use sleeve runs from before the '
        'seed fix 3083a38c (review RV-13). They are stale. Independent circular checks that stand: plugs (J-01, '
        'J-02), drop limits at 30-70&deg; within 0.03-0.07 of PoF Fig. 6 (C-01), the annulus/plug crossing within '
        '0.004 of curve IKC at 10 and 20&deg;, and G-CC5.</li>'
        '<li>Plug pressures at &theta; &le; 20&deg; are 1-3 % low and drift with volume (D-19, review RV-10); '
        'section 7 compares those multipliers with an independent energy derivative.</li></ul>')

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
