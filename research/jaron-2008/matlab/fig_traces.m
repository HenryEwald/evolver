% Advisory figure traces for research/jaron-2008 (Task 47 step 1).
% Each trace masks one published crop to a band around a hand-placed guide
% polyline, so digitize_curve sees one curve only. The guide selects pixels;
% the traced values come from the curve's pixels. Approval is user owned.
% Inputs: data/inputs/fig-traces.json. Optional workspace variable `only`
% (cell array of trace names) limits the run.
root = ev_project_root(mfilename('fullpath'));
addpath(fullfile(fileparts(root), 'lib', 'matlab'));
inputs = ev_read_inputs('fig-traces', root);
traces = inputs.traces; if isstruct(traces), traces = num2cell(traces); end
if ~exist('only', 'var'), only = {}; end
if ~exist('overwrite', 'var'), overwrite = false; end
for k = 1:numel(traces)
    t = traces{k};
    if ~isempty(only) && ~any(strcmp(only, t.name)), continue; end
    rgb = imread(ev_project_path(root, fullfile('figures', t.crop, 'published.png')));
    if size(rgb, 3) == 1, rgb = repmat(rgb, 1, 1, 3); end
    [h, w, ~] = size(rgb);
    cx = t.calibration.x; cy = t.calibration.y;   % crop pixels: x columns, y rows
    col2v = @(c) cx.values(1) + (c - cx.pixels(1)) / diff(cx.pixels) * diff(cx.values);
    row2v = @(r) cy.values(1) + (r - cy.pixels(1)) / diff(cy.pixels) * diff(cy.values);
    [C, R] = meshgrid(1:w, 1:h); X = col2v(C); Y = row2v(R);
    if isfield(t, 'track') && ~isempty(t.track)
        g = trackCurve(rgb, t, col2v, row2v, cx, cy);   % guide followed from a start point on the curve
    else
        g = t.guide;                               % rows [traced x, traced y] in data units
    end
    if t.transpose, along = Y; across = X; else, along = X; across = Y; end
    centre = interp1(g(:,1), g(:,2), along, 'linear', NaN);
    keep = abs(across - centre) <= t.halfwidth & along >= t.range(1) & along <= t.range(2);
    if isfield(t, 'prune')                         % drop isolated grid dots: keep pixels with at least t.prune dark neighbours in 7x7
        keep = keep & prunedDark(rgb, t);
    end
    if isfield(t, 'edge') && ~isempty(t.edge)      % edge of a filled marker region: topmost or lowest few pixels of each column
        hit = keep & sum((double(rgb) - reshape(double(t.color(:).'), 1, 1, 3)).^2, 3) <= t.tolerance^2;
        keep = false(size(hit));
        for c = 1:w
            r = find(hit(:, c)); if isempty(r), continue; end
            if strcmp(t.edge, 'top'), r = r(1:min(3, end)); else, r = r(max(1, end-2):end); end
            keep(r, c) = true;
        end
    end
    masked = rgb; for ch = 1:3, layer = masked(:,:,ch); layer(~keep) = 255; masked(:,:,ch) = layer; end
    if t.transpose
        masked = permute(masked, [2 1 3]);         % columns now follow the y axis
        cal.x = struct('pixels', [cy.pixels(1) 1; cy.pixels(2) 1], 'values', cy.values, 'scale', 'linear', 'unit', cy.unit);
        cal.y = struct('pixels', [1 cx.pixels(1); 1 cx.pixels(2)], 'values', cx.values, 'scale', 'linear', 'unit', cx.unit);
    else
        cal.x = struct('pixels', [cx.pixels(1) 1; cx.pixels(2) 1], 'values', cx.values, 'scale', 'linear', 'unit', cx.unit);
        cal.y = struct('pixels', [1 cy.pixels(1); 1 cy.pixels(2)], 'values', cy.values, 'scale', 'linear', 'unit', cy.unit);
    end
    out = fullfile('figures', t.name); folder = ev_project_path(root, out);
    if ~isfolder(folder), mkdir(folder); end
    imwrite(masked, fullfile(folder, 'published.png'));   % masked crop, git-ignored
    options = struct('root', root, 'outDir', out, 'color', t.color, 'tolerance', t.tolerance, ...
        'columnStep', 1, 'xRange', t.range, 'overwrite', overwrite);
    trace = digitize_curve(fullfile(out, 'published.png'), cal, options);
    fprintf('%s: %d advisory points, x %.4g..%.4g, approval pending\n', t.name, height(trace), min(trace.x), max(trace.x));
end

function g = trackCurve(rgb, t, col2v, row2v, cx, cy)
if numel(t.track.stop) == 2                       % follow both ways from the start point
    a = t; b = t; a.track.stop = t.track.stop(1); b.track.stop = t.track.stop(2);
    g = [trackCurve(rgb, a, col2v, row2v, cx, cy); trackCurve(rgb, b, col2v, row2v, cx, cy)];
    [~, keep] = unique(g(:, 1)); g = g(keep, :); return
end
% Follow one dark curve column by column (row by row when transposed) from
% t.track.start toward t.track.stop, taking the dark pixel run nearest the
% linear prediction from the last two accepted samples. Returns guide points.
dark = sum((double(rgb) - reshape(double(t.color(:).'), 1, 1, 3)).^2, 3) <= t.tolerance^2;
if isfield(t, 'prune'), dark = prunedDark(rgb, t); end
v2col = @(v) cx.pixels(1) + (v - cx.values(1)) / diff(cx.values) * diff(cx.pixels);
v2row = @(v) cy.pixels(1) + (v - cy.values(1)) / diff(cy.values) * diff(cy.pixels);
s = t.track.start; jump = t.track.jump;          % jump: largest accepted offset, pixels
if t.transpose
    dark = dark.'; a0 = round(v2row(s(1))); b = v2col(s(2)); a1 = round(v2row(t.track.stop));
    toAlong = row2v; toAcross = col2v;
else
    a0 = round(v2col(s(1))); b = v2row(s(2)); a1 = round(v2col(t.track.stop));
    toAlong = col2v; toAcross = row2v;
end
stepDir = sign(a1 - a0); pts = [a0 b]; slope = 0; miss = 0;
for a = a0+stepDir:stepDir:a1
    if a < 1 || a > size(dark, 2), break; end
    predicted = pts(end, 2) + slope * stepDir;
    cand = find(dark(:, a)); cand = cand(abs(cand - predicted) <= jump);
    if isempty(cand), miss = miss + 1; if miss > t.track.gap, break; end, continue; end
    runs = splitRuns(cand); centres = cellfun(@mean, runs);
    [~, i] = min(abs(centres - predicted)); next = centres(i);
    da = (a - pts(end, 1)) * stepDir; slope = 0.7 * slope + 0.3 * (next - pts(end, 2)) / da;
    pts(end+1, :) = [a next]; miss = 0; %#ok<AGROW>
end
step = max(1, round(size(pts, 1) / 60)); pts = pts([1:step:end end], :);
g = [toAlong(pts(:, 1)) toAcross(pts(:, 2))];
[~, order] = sort(g(:, 1)); g = g(order, :); [~, keep] = unique(g(:, 1)); g = g(keep, :);
end
function runs = splitRuns(idx)
breaks = [0; find(diff(idx) > 1); numel(idx)]; runs = cell(numel(breaks) - 1, 1);
for k = 1:numel(runs), runs{k} = idx(breaks(k)+1:breaks(k+1)); end
end
function dark = prunedDark(rgb, t)
dark = sum((double(rgb) - reshape(double(t.color(:).'), 1, 1, 3)).^2, 3) <= t.tolerance^2;
dark = dark & conv2(double(dark), ones(7), 'same') >= t.prune;
end
