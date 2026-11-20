function root = ev_project_root(start)
%EV_PROJECT_ROOT Find the enclosing v1 research project, without changing pwd.
if nargin < 1, start = pwd; end
root = char(java.io.File(char(start)).getCanonicalPath());
if isfile(root), root = fileparts(root); end
while ~isfile(fullfile(root, 'research.json'))
    parent = fileparts(root);
    if strcmp(parent, root) || isempty(parent)
        error('evolver:project', 'No enclosing research.json.');
    end
    root = parent;
end
manifest = jsondecode(fileread(fullfile(root, 'research.json')));
if ~isfield(manifest, 'kind') || ~strcmp(manifest.kind, 'evolver-research-project') || ...
        ~isfield(manifest, 'format_version') || manifest.format_version ~= 1
    error('evolver:project', 'Expected an Evolver research project v1.');
end
end
