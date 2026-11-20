% D-13: compare the common energy boundaries of the two published circle maps.
% This compares publications, not an engine replication of J-03.
clear functions
root = ev_project_root(mfilename('fullpath'));
metrics = struct(); comparisons = {};
for line = {'OK','IKC'}
    name = line{1}; paper = readBoundary(root, ['paper-fig6-' name]);
    pof = readBoundary(root, ['pof-fig16-' name]);
    low = max([10 min(paper(:,1)) min(pof(:,1))]);
    high = min([80 max(paper(:,1)) max(pof(:,1))]);
    angles = ceil(low):floor(high); assert(~isempty(angles));
    a = interp1(paper(:,1), paper(:,2), angles, 'linear');
    b = interp1(pof(:,1), pof(:,2), angles, 'linear');
    for k = 1:numel(angles)
        metrics.(sprintf('%s_th%02d', name, angles(k))) = struct('value', a(k), ...
            'reference', b(k), 'unit', 'V*', 'reference_unit', 'V*');
    end
    comparisons{end+1} = struct('boundary', name, 'angles', angles, ...
        'paper_volumes', a, 'pof_volumes', b, 'max_absolute_shift', max(abs(a-b))); %#ok<SAGROW>
end
shifts = cellfun(@(p) p.max_absolute_shift, comparisons);
result = struct('metrics', metrics, 'comparisons', {comparisons}, ...
    'tolerance', .05, 'agree_on_traced_common_boundaries', all(shifts <= .05), ...
    'method', 'Common wetting energy boundaries OK and IKC at one-degree samples inside both traced domains. The 0.05 V* bound is A-10, fixed before this comparison. Duplicate angle pixels are averaged before interpolation. This cannot establish that one publication redrew the other; existence envelopes are not present in both traced maps.');
ev_write_result('D-13', result, 'matlab/circular_map_trace_check.m', root, true);
fprintf('D-13 common-boundary maximum shifts: OK %.9g, IKC %.9g V*; tolerance0.05; agreement%d\n', ...
    shifts(1), shifts(2), result.agree_on_traced_common_boundaries);

function points = readBoundary(root, name)
table = ev_read_table(fullfile('figures', name, 'trace.csv'), root);
if strcmp(table.Properties.VariableUnits{1}, 'deg')
    angle = table{:,1}; volume = table{:,2};
else
    volume = table{:,1}; angle = table{:,2};
end
[theta, ~, group] = unique(angle); points = [theta accumarray(group, volume, [], @mean)];
end
