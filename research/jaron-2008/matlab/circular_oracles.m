% Analytic circular plug references, paper Eqs. 1-4 / PoF Eqs. 13-16.
clear functions
here = fileparts(mfilename('fullpath')); root = fileparts(here);
addpath(here, fullfile(fileparts(root), 'lib', 'matlab'));
angles = 10:10:80; refs = cell(1, numel(angles));
for k = 1:numel(angles)
    r = jaron_plug(angles(k)); r.theta = angles(k); refs{k} = r;
end
out = struct('producer', 'matlab', 'script', 'matlab/circular_oracles.m', ...
    'method', 'Closed-form unit-radius, unit-tension plug; reference values only.', 'points', {refs});
ev_write_json(fullfile(root, 'data/inputs/circular-oracles.json'), out, false);
disp('Wrote eight analytic circular plug reference rows.');
