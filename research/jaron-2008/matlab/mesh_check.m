% A-06: circular plug limit at two fixed mesh lengths.
clear functions
here = fileparts(mfilename('fullpath')); root = fileparts(here);
addpath(here, fullfile(fileparts(root), 'lib', 'matlab'));
inputs = ev_read_inputs('A-06', root); cases = inputs.cases;
if isstruct(cases), cases = num2cell(cases); end
assert(numel(cases)==2);
coarse = cases{1}; fine = cases{2};
assert(strcmp(coarse.point.replay,'pass') && strcmp(fine.point.replay,'pass'));
shift = abs(coarse.point.v_fail - fine.point.v_fail);
result = struct('cases',{cases},'boundary_shift',shift,'tolerance',inputs.tolerance, ...
    'passed',shift<inputs.tolerance,'method','Absolute failed-endpoint shift at theta30; both brackets are <=0.01 V*. Every cited run has passing CLI replay.');
if ~result.passed, result.status = 'discrepancy'; end
ev_write_result('A-06', result, 'matlab/mesh_check.m', root, true);
fprintf('A-06 boundary shift %.17g V*, tolerance %.17g: %d\n',shift,inputs.tolerance,result.passed);
