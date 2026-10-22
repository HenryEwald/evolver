function path = ev_project_path(root, relative)
%EV_PROJECT_PATH Resolve a project-relative path, including existing symlinks.
root = ev_project_root(root);
relative = char(relative);
if isempty(relative) || any(relative == char(0)) || ...
        ~isempty(regexp(relative, '^([A-Za-z]:|/|\\)', 'once'))
    error('evolver:path', 'A nonempty project-relative path is required.');
end
path = char(java.io.File(fullfile(root, relative)).getCanonicalPath());
prefix = [strip(root, 'right', filesep) filesep];
if ispc, test = lower(path); prefix = lower(prefix); else, test = path; end
if ~startsWith(test, prefix)
    error('evolver:path', 'Path leaves the research project.');
end
end
