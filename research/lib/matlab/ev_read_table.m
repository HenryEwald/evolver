function [values, metadata] = ev_read_table(relative, root)
%EV_READ_TABLE Read name [unit] CSV columns plus their JSON sidecar.
if nargin < 2, root = ev_project_root(); end
path = ev_project_path(root, relative);
options = detectImportOptions(path, 'FileType', 'text', 'Delimiter', ',', 'VariableNamingRule', 'preserve');
options.VariableNamesLine = 1; options.VariableUnitsLine = 0; options.DataLines = [2 Inf];
values = readtable(path, options); metadata = struct();
sidecar = ev_project_path(root, [char(relative) '.json']);
if isfile(sidecar), metadata = jsondecode(fileread(sidecar)); end
names = values.Properties.VariableNames; units = repmat({''}, size(names));
for i = 1:numel(names)
    match = regexp(names{i}, '^(.*?)\s*\[([^\]]*)\]\s*$', 'tokens', 'once');
    if ~isempty(match), names{i} = strtrim(match{1}); units{i} = match{2}; end
    key = matlab.lang.makeValidName(names{i});
    if isfield(metadata, 'units') && isfield(metadata.units, key)
        declared = metadata.units.(key);
        if ~isempty(units{i}) && ~strcmp(units{i}, declared)
            error('evolver:units', 'Header and sidecar units disagree for %s.', names{i});
        end
        units{i} = declared;
    end
end
if numel(unique(names)) ~= numel(names), error('evolver:columns', 'Duplicate column names after removing units.'); end
values.Properties.VariableNames = names; values.Properties.VariableUnits = units;
end
