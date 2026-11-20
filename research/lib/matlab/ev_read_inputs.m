function inputs = ev_read_inputs(target, root)
%EV_READ_INPUTS Read data/inputs/<target>.json inside a research project.
if nargin < 2, root = ev_project_root(); end
target = char(target);
if isempty(regexp(target, '^[A-Za-z0-9][A-Za-z0-9._-]*$', 'once'))
    error('evolver:target', 'Invalid target ID.');
end
inputs = jsondecode(fileread(ev_project_path(root, ['data/inputs/' target '.json'])));
end
