% J-01 / J-02: plug minimum volume (Eq. 1) and minimum-plug energy (Eqs. 2-4) against engine runs.
% Inputs data/inputs/J-0N.json: points(k) = {theta, run_id, v_limit (J-01) or volume and energy (J-02), replay}; the references are computed here.
root = ev_project_root(mfilename('fullpath'));
target = 'J-01'; if exist('target_override', 'var'), target = target_override; end
inputs = ev_read_inputs(target, root); pts = inputs.points; if isstruct(pts), pts = num2cell(pts); end
metrics = struct(); rows = zeros(numel(pts), 4);
for k = 1:numel(pts)
    p = pts{k}; ref = jaron_plug(p.theta);
    assert(strcmp(p.replay, 'pass'), 'Every cited engine run must pass replay_cli.');
    if strcmp(target, 'J-02'), ref = jaron_plug(p.theta, p.volume); end
    if strcmp(target, 'J-01'), value = p.v_limit; reference = ref.vmin; unit = 'V*';
    else, value = p.energy; reference = ref.energy; unit = 'E*'; end
    metrics.(sprintf('th%02d', p.theta)) = struct('value', value, 'reference', reference, 'unit', unit, 'reference_unit', unit);
    rows(k, :) = [p.theta value reference (value - reference) / reference];
end
result = struct('metrics', metrics, 'run_ids', {cellfun(@(p) p.run_id, pts, 'UniformOutput', false)}, ...
    'replay', {cellfun(@(p) p.replay, pts, 'UniformOutput', false)}, ...
    'max_relative_error', max(abs(rows(:, 4))), 'citation', 'paper Eqs. 1-4; 2006 paper Eqs. 13-16', ...
    'method', 'Engine values from existence_find brackets/runs; closed-form references from jaron_plug.m. No digitized comparison.');
if isfile(fullfile(root, 'data/inputs/validity-hold.json'))
    hold = ev_read_inputs('validity-hold', root); result.validity_review = hold;
    if ~isfield(hold, 'active') || hold.active, result.status = 'partial'; end
end
ev_write_result(target, result, 'matlab/J_01.m', root, true);
fprintf('%s max relative error %.6g\n', target, result.max_relative_error);
