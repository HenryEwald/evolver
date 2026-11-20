function ev_write_json(path, value, overwrite)
%EV_WRITE_JSON Write UTF-8 JSON through a sibling file; refuse implicit replace.
if nargin < 3, overwrite = false; end
if isfile(path) && ~overwrite, error('evolver:overwrite', 'File exists: %s', path); end
folder = fileparts(path); if ~isfolder(folder), mkdir(folder); end
temporary = [tempname(folder) '.json'];
cleanup = onCleanup(@() removeTemporary(temporary));
fid = fopen(temporary, 'w', 'n', 'UTF-8');
if fid < 0, error('evolver:write', 'Cannot create JSON output.'); end
closeFile = onCleanup(@() fclose(fid));
bytes = unicode2native([jsonencode(value, 'PrettyPrint', true) newline], 'UTF-8');
if fwrite(fid, bytes, 'uint8') ~= numel(bytes), error('evolver:write', 'Short JSON write.'); end
clear closeFile
options = javaArray('java.nio.file.CopyOption', double(overwrite));
if overwrite
    options(1) = javaMethod('valueOf', 'java.nio.file.StandardCopyOption', 'REPLACE_EXISTING');
end
javaMethod('move', 'java.nio.file.Files', java.io.File(temporary).toPath(), java.io.File(path).toPath(), options);
clear cleanup
end
function removeTemporary(path)
if isfile(path), delete(path); end
end
