function metadata = ev_write_table(values, relative, root, overwrite, metadata)
%EV_WRITE_TABLE Write full-precision CSV with name [unit] headers and sidecar.
if nargin < 3, root = ev_project_root(); end
if nargin < 4, overwrite = false; end
if nargin < 5, metadata = struct(); end
if ~istable(values), error('evolver:table', 'A MATLAB table is required.'); end
path = ev_project_path(root, relative); sidecar = ev_project_path(root, [char(relative) '.json']);
if ~overwrite && (isfile(path) || isfile(sidecar)), error('evolver:overwrite', 'CSV or sidecar exists.'); end
names = values.Properties.VariableNames; units = values.Properties.VariableUnits;
if isempty(units), units = repmat({'unspecified'}, size(names)); end
metadata.columns = names; metadata.units = struct(); metadata.rows = height(values);
headers = cell(size(names));
for i = 1:numel(names)
    if isempty(units{i}), units{i} = 'unspecified'; end
    headers{i} = csvCell([names{i} ' [' units{i} ']']);
    metadata.units.(matlab.lang.makeValidName(names{i})) = units{i};
end
lines = cell(height(values)+1, 1); lines{1} = strjoin(headers, ',');
cells = table2cell(values);
for r = 1:height(values)
    row = cell(1, width(values));
    for c = 1:width(values), row{c} = csvCell(cells{r,c}); end
    lines{r+1} = strjoin(row, ',');
end
bytes = unicode2native([strjoin(lines, newline) newline], 'UTF-8');
digest = java.security.MessageDigest.getInstance('SHA-256'); digest.update(typecast(uint8(bytes), 'int8'));
metadata.csv_sha256 = lower(reshape(dec2hex(typecast(digest.digest(), 'uint8'), 2).', 1, []));
folder = fileparts(path); if ~isfolder(folder), mkdir(folder); end
temporary = [tempname(folder) '.csv']; cleanup = onCleanup(@() removeTemporary(temporary));
fid = fopen(temporary, 'w'); if fid < 0, error('evolver:write', 'Cannot create table output.'); end
closeFile = onCleanup(@() fclose(fid));
if fwrite(fid, bytes, 'uint8') ~= numel(bytes), error('evolver:write', 'Short CSV write.'); end
clear closeFile
% Prepare the sidecar first; neither output is silently replaced.
ev_write_json(sidecar, metadata, overwrite);
options = javaArray('java.nio.file.CopyOption', double(overwrite));
if overwrite, options(1) = javaMethod('valueOf', 'java.nio.file.StandardCopyOption', 'REPLACE_EXISTING'); end
javaMethod('move', 'java.nio.file.Files', java.io.File(temporary).toPath(), java.io.File(path).toPath(), options);
clear cleanup
end
function value = csvCell(input)
if isnumeric(input) && isscalar(input)
    if ~isfinite(input), error('evolver:table', 'Nonfinite table values require explicit missing-data handling.'); end
    value = sprintf('%.17g', input);
elseif islogical(input) && isscalar(input), value = sprintf('%d', input);
elseif (isstring(input) && isscalar(input)) || ischar(input), value = char(input);
else, error('evolver:table', 'Each CSV cell must be a scalar number or text.');
end
value = ['"' strrep(value, '"', '""') '"'];
end
function removeTemporary(path)
if isfile(path), delete(path); end
end
