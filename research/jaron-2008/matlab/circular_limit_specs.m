% Published limits select seeds only; existence_find determines every limit.
clear functions
here = fileparts(mfilename('fullpath')); root = fileparts(here);
addpath(here, fullfile(fileparts(root), 'lib', 'matlab'));
families = {'drop','sleeve'}; traces = {'pof-fig6-droplet-max','pof-fig6-annular-max'};
cases = {};
for k = 1:numel(families)
    trace = readtable(fullfile(root, 'figures', traces{k}, 'trace.csv'), 'VariableNamingRule','preserve');
    x = trace{:,1}; y = trace{:,2}; [x, keep] = unique(x); y = y(keep);
    for theta = 10:10:80
        reference = interp1(x, y, theta, 'linear');
        assert(isfinite(reference));
        seeds = unique([max(.1, reference-.3), 1, .5, .2], 'stable');
        cases{end+1} = struct('family', families{k}, 'theta', theta, ...
            'trace', traces{k}, 'published_vmax', reference, 'seeds', seeds); %#ok<SAGROW>
    end
end
out = struct('producer','matlab','script','matlab/circular_limit_specs.m', ...
    'purpose','Published limits guide seed placement only; smaller fallback volumes handle failed seed solves.', ...
    'cases',{cases});
ev_write_json(fullfile(root, 'data/inputs/circular-limit-specs.json'), out, true);
disp('Prepared sixteen drop/sleeve maximum-search seed lists.');
