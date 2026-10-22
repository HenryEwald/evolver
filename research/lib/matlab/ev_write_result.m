function [path, result] = ev_write_result(target, result, script, root, overwrite)
%EV_WRITE_RESULT Publish numerical evidence with the actual MATLAB provenance.
if nargin < 4, root = ev_project_root(); end
if nargin < 5, overwrite = false; end
root = ev_project_root(root); target = char(target);
if isempty(regexp(target, '^[A-Za-z0-9][A-Za-z0-9._-]*$', 'once')) || ~isstruct(result) || ~isscalar(result)
    error('evolver:result', 'Target ID and scalar result struct are required.');
end
script = strrep(char(script), '\', '/');
scriptPath = ev_project_path(root, script);
script = strrep(scriptPath(numel(root)+2:end), filesep, '/');
if ~startsWith(script, 'matlab/') || ~isfile(scriptPath)
    error('evolver:script', 'The producer script must exist under project/matlab/.');
end
result.kind = 'evolver-research-result'; result.format_version = 1; result.target = target;
result.producer = struct('tool', 'matlab', 'script', script, ...
    'script_sha256', textHash(fileread(scriptPath)), 'matlab_release', version('-release'));
result.created = char(datetime('now', 'TimeZone', 'UTC', 'Format', "yyyy-MM-dd'T'HH:mm:ss.SSS'Z'"));
if ~isfield(result, 'status'), result.status = 'ok'; end
if ~isfield(result, 'metrics'), result.metrics = struct(); end
if ~isfield(result, 'figures'), result.figures = {}; end
for i = 1:numel(result.figures)
    if iscell(result.figures), figure = result.figures{i}; else, figure = result.figures(i); end
    if ~isfile(ev_project_path(root, figure)), error('evolver:figure', 'Missing figure file.'); end
end
input = ['data/inputs/' target '.json']; inputPath = ev_project_path(root, input);
result.inputs = struct('path', input);
if isfile(inputPath), result.inputs.sha256 = textHash(fileread(inputPath)); end
path = ev_project_path(root, ['data/results/' target '.result.json']);
ev_write_json(path, result, overwrite);
end
function value = textHash(text)
digest = java.security.MessageDigest.getInstance('SHA-256');
digest.update(typecast(uint8(unicode2native(text, 'UTF-8')), 'int8'));
value = lower(reshape(dec2hex(typecast(digest.digest(), 'uint8'), 2).', 1, []));
end
