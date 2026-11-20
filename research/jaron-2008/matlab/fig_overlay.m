% Review overlay: every trace of one crop drawn on the unmasked crop.
% Writes figures/<crop>/page-overlay.png (git-ignored; derived from the page).
% Workspace variable `crop` names the crop folder.
root = ev_project_root(mfilename('fullpath'));
addpath(fullfile(fileparts(root), 'lib', 'matlab'));
inputs = ev_read_inputs('fig-traces', root);
traces = inputs.traces; if isstruct(traces), traces = num2cell(traces); end
rgb = imread(ev_project_path(root, fullfile('figures', crop, 'published.png')));
if size(rgb, 3) == 1, rgb = repmat(rgb, 1, 1, 3); end
[h, w, ~] = size(rgb); colours = [230 0 0; 0 150 255; 0 170 0; 255 140 0; 170 0 200; 200 180 0];
n = 0; names = {};
for k = 1:numel(traces)
    t = traces{k}; if ~strcmp(t.crop, crop), continue; end
    n = n + 1; names{end+1} = t.name; %#ok<SAGROW>
    p = ev_read_table(fullfile('figures', t.name, 'trace.csv'), root);
    cx = t.calibration.x; cy = t.calibration.y;
    if t.transpose, V = p{:,2}; Y = p{:,1}; else, V = p{:,1}; Y = p{:,2}; end
    cols = cx.pixels(1) + (V - cx.values(1)) / diff(cx.values) * diff(cx.pixels);
    rows = cy.pixels(1) + (Y - cy.values(1)) / diff(cy.values) * diff(cy.pixels);
    c = colours(mod(n-1, size(colours,1)) + 1, :);
    for i = 1:numel(cols)
        r = max(1, round(rows(i))-1):min(h, round(rows(i))+1); q = max(1, round(cols(i))-1):min(w, round(cols(i))+1);
        for ch = 1:3, rgb(r, q, ch) = c(ch); end
    end
end
imwrite(rgb, ev_project_path(root, fullfile('figures', crop, 'page-overlay.png')));
fprintf('%s: %d traces drawn (%s)\n', crop, n, strjoin(names, ', '));
