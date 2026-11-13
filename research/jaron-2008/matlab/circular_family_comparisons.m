% Task47 C-01..C-05. References are interpolated from approved raster traces.
% Run after scripts/collect_circular_evidence.py; every numeric run is replayed.
clear functions
root = ev_project_root(mfilename('fullpath'));
for number = 1:5
    target = sprintf('C-%02d', number); inputs = ev_read_inputs(target, root);
    metrics = struct(); comparisons = {}; gaps = {}; run_ids = {};
    if number <= 2
        limits = cells(inputs.limits);
        trace = 'pof-fig6-droplet-max'; if number == 2, trace = 'pof-fig6-annular-max'; end
        for k = 1:numel(limits)
            item = limits{k}; p = item.accepted; requireReplay(p);
            reference = traceValue(root, trace, p.theta);
            assert(isfinite(reference), 'Missing maximum-volume reference.');
            name = sprintf('th%02d', p.theta);
            metrics.(name) = metric(decimal(p.requested_volume), reference, 'V*');
            entry = struct('point', p, 'boundary', item.boundary, ...
                'failed', item.failed, 'trace', trace, 'reference', reference);
            if number == 1
                expected = {'unstable'};
                if p.theta < 20, expected = {'loop_proximity'};
                elseif p.theta == 20, expected = {'unstable','loop_proximity'}; end
                entry.expected_causes = expected;
                entry.cause_agrees = any(strcmp(item.boundary.cause, expected));
                entry.cause_note = 'PoF section III.C: wrap below about20 degrees, instability above; theta20 is the crossover sample.';
            else
                drops = cells(inputs.drop_limits);
                match = find(cellfun(@(d) d.accepted.theta == p.theta, drops));
                if numel(match) == 1
                    drop = drops{match}.accepted; requireReplay(drop);
                    entry.drop_limit = drop;
                    entry.annulus_outlasts_drop = decimal(p.requested_volume) > decimal(drop.requested_volume);
                    entry.published_ordering_expectation = p.theta < 13;
                end
            end
            comparisons{end+1} = entry; %#ok<SAGROW>
            run_ids{end+1} = p.run_id; %#ok<SAGROW>
        end
        if numel(limits) ~= 8, gaps{end+1} = 'Missing wetting-angle maximum searches.'; end
    elseif number <= 4
        points = cells(inputs.points); seen = [];
        for k = 1:numel(points)
            p = points{k}; requireReplay(p); theta = p.theta; volume = decimal(p.volume);
            energy = decimal(p.energy); pressure = decimal(p.pressure); seen(end+1) = theta; %#ok<SAGROW>
            prefix = sprintf('th%02d_sample%04d_', theta, k);
            if number == 3
                [metrics, comparisons, gaps] = compare(metrics, comparisons, gaps, root, ...
                    [prefix 'energy'], sprintf('pof-fig8-theta%d', theta), volume, energy, 'E*', p);
                if any(theta == [70 80])
                    [metrics, comparisons, gaps] = compare(metrics, comparisons, gaps, root, ...
                        [prefix 'pressure'], sprintf('pof-fig10-theta%d', theta), volume, pressure, 'P*', p);
                end
            else
                sphereEnergy = (36*pi*volume^2)^(1/3);
                values = [energy energy/sphereEnergy pressure]; units = {'E*','E/E_sphere','P*'};
                for j = 1:3
                    [metrics, comparisons, gaps] = compare(metrics, comparisons, gaps, root, ...
                        [prefix sprintf('fig%d', j+11)], sprintf('pof-fig%d-theta%d', j+11, theta), ...
                        volume, values(j), units{j}, p);
                end
            end
            run_ids{end+1} = p.run_id; %#ok<SAGROW>
        end
        if ~all(ismember(10:10:80, seen)), gaps{end+1} = 'Missing angle coverage in accepted samples.'; end
        if number == 3
            gaps{end+1} = 'PoF Fig10 pressure curve identities at theta10..60 remain unresolved; no invented comparisons.';
        end
    else
        families = {'drop','sleeve','plug'};
        for f = 1:numel(families)
            family = families{f}; points = cells(inputs.(family)); seen = [];
            for k = 1:numel(points)
                p = points{k}; if ~any(p.theta == [10 60]), continue; end
                requireReplay(p); seen(end+1) = p.theta; %#ok<SAGROW>
                if p.theta == 10 && ~strcmp(family, 'plug')
                    suffix = '10drop-ann';
                elseif strcmp(family, 'sleeve')
                    suffix = '60ann';
                else
                    suffix = sprintf('%d%s', p.theta, family);
                end
                name = sprintf('%s_th%02d_sample%04d', family, p.theta, k);
                [metrics, comparisons, gaps] = compare(metrics, comparisons, gaps, root, name, ...
                    ['pof-fig15-' suffix], decimal(p.volume), decimal(p.energy), 'E*', p);
                run_ids{end+1} = p.run_id; %#ok<SAGROW>
            end
            if ~all(ismember([10 60], seen)), gaps{end+1} = ['Missing Fig15 angle coverage: ' family]; end
        end
    end
    if isfield(inputs, 'gaps') && ~isempty(inputs.gaps), gaps{end+1} = inputs.gaps; end
    result = struct('metrics', metrics, 'comparisons', {comparisons}, 'gaps', {gaps}, ...
        'run_ids', {unique(run_ids)}, 'method', ...
        'Linear interpolation inside each approved trace domain only; no extrapolation. Engine decimal strings converted in MATLAB. Circle R=1, sigma=1, gap constant1. Pressure uses the engine body-pressure sign shown in PoF Figs10/14. Instability is nonterminal only for the annular family (A-13).');
    if ~isempty(gaps), result.status = 'partial'; end
    ev_write_result(target, result, 'matlab/circular_family_comparisons.m', root, true);
    fprintf('%s: %d metrics; %d explicit coverage gaps\n', target, numel(fieldnames(metrics)), numel(gaps));
end

function out = cells(value)
if iscell(value), out = value; elseif isempty(value), out = {}; else, out = num2cell(value); end
end
function value = decimal(value)
if ischar(value) || isstring(value), value = str2double(value); end
assert(isnumeric(value) && isscalar(value) && isfinite(value));
end
function requireReplay(point)
assert(strcmp(point.replay, 'pass'), 'Every cited numeric run must pass fresh CLI replay.');
end
function out = metric(value, reference, unit)
out = struct('value', value, 'reference', reference, 'unit', unit, 'reference_unit', unit);
end
function reference = traceValue(root, trace, x)
persistent cacheRoot cache
if isempty(cacheRoot) || ~strcmp(cacheRoot,root)
    cacheRoot = root; cache = containers.Map('KeyType','char','ValueType','any');
end
if ~isKey(cache,trace)
    table = ev_read_table(fullfile('figures', trace, 'trace.csv'), root);
    [xs, keep] = unique(table{:,1}); cache(trace) = [xs table{keep,2}];
end
points = cache(trace);
reference = interp1(points(:,1), points(:,2), x, 'linear', NaN);
end
function [metrics, comparisons, gaps] = compare(metrics, comparisons, gaps, root, name, trace, x, value, unit, point)
reference = traceValue(root, trace, x);
if ~isfinite(reference)
    gaps{end+1} = struct('trace', trace, 'x', x, 'run_id', point.run_id, 'reason', 'Outside traced domain; not extrapolated.');
    return
end
metrics.(name) = metric(value, reference, unit);
comparisons{end+1} = struct('metric', name, 'trace', trace, 'x', x, 'point', point);
end
