"""Read stored engine transcripts; diagnose chatter without running Evolver."""
import argparse
from collections import Counter
from decimal import Decimal
import hashlib
import json
from pathlib import Path
import re

ENERGY = re.compile(r'^\s*\d+\.\s+area:\s+\S+\s+energy:\s+(\S+)\s+scale:\s+(\S+)')
LIMIT = Decimal('1e-10')
DROP = Decimal('1e-5')  # Descriptive pattern counter, never a solver gate.

def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def read(path):
    return json.loads(path.read_text(encoding='utf-8-sig'))

def uncertainty(value):
    return Decimal(5).scaleb(value.as_tuple().exponent - 1)

def span_bounds(rows):
    energies = [r[1] for r in rows]
    lower = max(e-uncertainty(e) for e in energies) - min(e+uncertainty(e) for e in energies)
    upper = max(e+uncertainty(e) for e in energies) - min(e-uncertainty(e) for e in energies)
    return {'printed_span': str(max(energies)-min(energies)),
            'rounding_lower_bound': str(max(Decimal(0), lower)), 'rounding_upper_bound': str(upper)}

def audit(folder, prior):
    status = read(folder / 'status.json')
    result = read(folder / 'results.json')
    state = result.get('engine_state', {})
    parameters = {p['name']: p.get('value') for p in state.get('parameters', [])}
    row = {'run_id': folder.name, 'status': status['status'], 'replay': status.get('replay'),
           'recorded_converged': result.get('converged'), 'prior_certified_observation': folder.name in prior,
           'source_sha256': {name: digest(folder / name) for name in
                            ('model.fe', 'run.cmd', 'transcript.txt', 'results.json', 'status.json')}}
    if not {'gui_converge_previous', 'gui_converge_steps'} <= parameters.keys():
        return {**row, 'audit': 'unavailable', 'reason': 'Final convergence parameters absent'}
    steps_value = Decimal(parameters['gui_converge_steps'])
    if not steps_value.is_finite() or steps_value != steps_value.to_integral_value() or steps_value < 1:
        return {**row, 'audit': 'unavailable', 'reason': 'No complete final convergence iteration'}
    steps = int(steps_value)
    text = (folder / 'transcript.txt').read_text(encoding='utf-8', errors='strict')
    rows = []
    for number, line in enumerate(text.splitlines(), 1):
        match = ENERGY.match(line)
        if match:
            energy, scale = map(Decimal, match.groups())
            if energy.is_finite() and scale.is_finite():
                rows.append((number, energy, scale))
    energy = Decimal(state['total_energy'])
    delta = abs(Decimal(parameters['gui_converge_previous']) - energy)
    row.update(final_steps=steps, engine_last_absolute_change=str(delta),
               engine_original_single_step_pass=delta <= LIMIT,
               final_conjugate_gradient=state.get('solver', {}).get('conjugate_gradient'))
    if len(rows) < steps + 1 or abs(rows[-1][1]-energy) > uncertainty(rows[-1][1]):
        return {**row, 'audit': 'unavailable', 'reason': 'Printed final trace incomplete or not aligned to final engine energy',
                'energy_rows': len(rows)}
    tail = rows[-(min(2000, steps)+1):]
    changes = [tail[i][1]-tail[i-1][1] for i in range(1, len(tail))]
    drops = [i for i, change in enumerate(changes, 1) if change < -DROP]
    rebounds = [i for i, change in enumerate(changes, 1) if change > DROP]
    spacing = Counter(b-a for a, b in zip(drops, drops[1:]))
    window = rows[-11:] if steps >= 10 else rows[-(steps+1):]
    bounds = span_bounds(window)
    chatter = len(drops) >= 3 and len(rebounds) >= 3
    terminal_changes = [window[i][1]-window[i-1][1] for i in range(1, len(window))]
    terminal_chatter = chatter and any(c < -DROP for c in terminal_changes) and any(c > DROP for c in terminal_changes)
    row.update(audit='chatter_observed' if chatter else 'no_large_dip_chatter_observed',
        final_tail_steps=len(changes), tail_increases=sum(c > 0 for c in changes),
        tail_large_drops=len(drops), tail_large_rebounds=len(rebounds),
        drop_spacing_histogram={str(k): v for k, v in sorted(spacing.items())},
        final_window_energy_samples=len(window), final_window=bounds,
        chatter_at_stop=terminal_chatter,
        window_exceeds_original_numeric_limit=Decimal(bounds['rounding_lower_bound']) > LIMIT,
        tail_scale_min=str(min(r[2] for r in tail)), tail_scale_max=str(max(r[2] for r in tail)),
        tail_scale_median=str(sorted(r[2] for r in tail)[len(tail)//2]),
        positive_hessian_index_counts=dict(sorted(Counter(re.findall(
            r'WARNING\s+1825:\s*Hessian not positive definite\.\s*Index:\s*(\d+)', text)).items())),
        convergence_claim='withdrawn_for_scientific_use_chatter_at_stop' if terminal_chatter and result.get('converged') else
            ('original_single_step_check_only_no_equilibrium_claim' if result.get('converged') else 'not_converged'))
    peaks = [(Decimal(i-1), tail[i-1][1]) for i in drops]
    if len(peaks) >= 3:
        n = Decimal(len(peaks))
        sx, sy = sum(x for x, y in peaks), sum(y for x, y in peaks)
        slope = (n*sum(x*y for x, y in peaks)-sx*sy)/(n*sum(x*x for x, y in peaks)-sx*sx)
        row['pre_dip_peak_regression_slope_per_step'] = str(slope)
    if folder.name.startswith('20261027-060854-'):
        row['final_window_samples'] = [{'transcript_line': n, 'energy_printed': str(e), 'scale_printed': str(s)}
                                       for n, e, s in window]
    return row

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--project', type=Path, required=True)
    parser.add_argument('--out', type=Path, required=True)
    args = parser.parse_args()
    assert not args.out.exists(), 'Use a fresh output; preserve earlier evidence'
    project = args.project.resolve()
    prior = {p['run_id'] for p in read(project / 'reports/R3.1-certified-probes.json')['probes']}
    rows, excluded = [], []
    for folder in sorted((project / 'runs').glob('20*')):
        if not (folder / 'status.json').exists():
            continue
        status = read(folder / 'status.json')
        assert status['status'] not in ('queued', 'running') and status.get('replay') != 'running', folder
        if status.get('run_kind') != 'critical_fill_probe':
            continue
        required = ('model.fe', 'run.cmd', 'transcript.txt', 'results.json')
        if not all((folder / name).exists() for name in required):
            excluded.append({'run_id': folder.name, 'reason': 'Missing transcript/model/commands/results'})
            continue
        if 'gui_converge_previous' not in (folder / 'model.fe').read_text(encoding='utf-8'):
            excluded.append({'run_id': folder.name, 'reason': 'No generated single-step convergence loop'})
            continue
        rows.append(audit(folder, prior))
    assert prior <= {r['run_id'] for r in rows}, 'Every earlier certified observation must be audited'
    output = {'kind': 'evolver-research-convergence-transcript-audit', 'format_version': 1,
        'scientific_result': False, 'new_solver_or_replay_runs': 0,
        'method': {'energy_source': 'engine transcript printed decimals; final last-step delta from engine_state strings',
            'tail_steps_max': 2000, 'diagnostic_large_drop_threshold': str(DROP), 'final_energy_samples': 11,
            'original_single_step_limit': str(LIMIT),
            'rounding': 'Window bounds include half a printed last-place unit per sample',
            'classification': 'At least3 drops and3 rebounds exceeding descriptive1e-5 in the final tail; not a new acceptance gate',
            'limitation': 'Window span is diagnostic only, not a retroactive gate. Monotone tails naturally span multiple single-step limits. Contact-set changes and final Hessian index cannot be inferred from energy alone.'},
        'audit_script_sha256': digest(Path(__file__)), 'runs': rows, 'excluded': excluded,
        'summary': dict(Counter(r['audit'] for r in rows)),
        'prior_certified_observations': len(prior),
        'prior_certified_with_chatter': [r['run_id'] for r in rows if r['prior_certified_observation'] and r['audit'] == 'chatter_observed'],
        'converged_records_with_chatter': [r['run_id'] for r in rows if r.get('recorded_converged') and r['audit'] == 'chatter_observed']}
    output['converged_records_with_terminal_chatter'] = [r['run_id'] for r in rows if r.get('recorded_converged') and r.get('chatter_at_stop')]
    args.out.parent.mkdir(parents=True, exist_ok=True)
    with args.out.open('x', encoding='utf-8') as stream:
        json.dump(output, stream, indent=2)
        stream.write('\n')
    print(json.dumps({k: output[k] for k in ('summary', 'prior_certified_observations',
          'prior_certified_with_chatter', 'converged_records_with_chatter')}, indent=2))

if __name__ == '__main__':
    main()
