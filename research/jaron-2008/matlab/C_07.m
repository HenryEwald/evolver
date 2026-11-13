% C-07: plug lines over the seed-to-limit range and the theta20 worked example.
root = ev_project_root(mfilename('fullpath')); inputs = ev_read_inputs('C-07', root);
metrics = struct(); points = inputs.points;
if isstruct(points), points = num2cell(points); end
for k = 1:numel(points)
    p = points{k}; assert(all(strcmp(p.replay, 'pass')), 'Passing CLI replays required.');
    ref = jaron_plug(p.theta, p.volumes);
    prefix = sprintf('th%02d_', p.theta);
    slope = diff(p.energies) / diff(p.volumes);
    metrics.([prefix 'slope']) = struct('value', slope, 'reference', ref.slope, 'unit', 'E*/V*', 'reference_unit', 'E*/V*');
    for j = 1:2
        metrics.(sprintf('%senergy%d', prefix, j)) = struct('value', p.energies(j), 'reference', ref.energy(j), 'unit', 'E*', 'reference_unit', 'E*');
        metrics.(sprintf('%spressure%d', prefix, j)) = struct('value', -p.pressures(j), 'reference', ref.pressure, 'unit', 'P*', 'reference_unit', 'P*');
    end
end
p = inputs.worked; ref = jaron_plug(p.theta, p.volumes);
assert(all(strcmp(p.replay, 'pass')), 'Worked example needs passing CLI replays.');
for j = 1:2
    metrics.(sprintf('worked_energy%d', j)) = struct('value', p.energies(j), 'reference', ref.energy(j), 'unit', 'E*', 'reference_unit', 'E*');
    metrics.(sprintf('worked_pressure%d', j)) = struct('value', -p.pressures(j), 'reference', ref.pressure, 'unit', 'P*', 'reference_unit', 'P*');
end
worked = struct('volumes', p.volumes, 'energies', p.energies, 'run_ids', {p.run_ids}, ...
    'one_minus_two_energy', p.energies(2) - 2*p.energies(1), ...
    'one_plug_beats_two', p.energies(2) < 2*p.energies(1));
result = struct('metrics', metrics, 'points', {points}, 'worked', worked, ...
    'method', 'Recorded engine energies; reported body pressure has the opposite sign to the paper capillary pressure. Analytic references from jaron_plug.m.');
if isfile(fullfile(root, 'data/inputs/validity-hold.json'))
    hold = ev_read_inputs('validity-hold', root); result.validity_review = hold;
    if ~isfield(hold, 'active') || hold.active, result.status = 'partial'; end
end
ev_write_result('C-07', result, 'matlab/C_07.m', root, true);
disp('C-07 numeric evidence written; all tolerances remain fixed in research.json.');
