% J-05 and J-06: connected sleeves in the elliptic tube (Task 48, trimmed by
% U-15). The sleeve searches ran in the Task 49 batches; the collector freezes
% the latest search per AR and theta (sleeve_searches) next to the map.
% J-05: the accepted sleeve branch E*(V*) of the frozen map against the
% paper's stadium sleeve traces (Fig. 13), mean E* offset over the common V*
% range in units of 0.1, as J-08 does for drops. A difference is a shape
% shift, not a pass/fail error (review gate).
% J-06: at theta 10 deg, the largest solved AR with a connected sleeve and the
% first without one, against the paper's stadium statement (to AR 1.7, not 3.0).
clear functions
root = ev_project_root(mfilename('fullpath'));
inputs = ev_read_inputs('J-05',root);
points = ev_read_table(fullfile(inputs.map_folder,'points.csv'),root);
searches = inputs.sleeve_searches; if isstruct(searches), searches = num2cell(searches); end

% J-05
metrics = struct(); comparisons = {}; gaps = {};
for k = 1:numel(inputs.ars)
    ar = str2double(inputs.ars{k}); factor = inputs.estar_per_energy.(matlab.lang.makeValidName(inputs.ars{k}));
    for theta = [10 20 60]
        trace = sprintf('paper-fig13-AR%g-theta%d',ar,theta); path = fullfile('figures',trace,'trace.csv');
        rows = points(points.geometry == ar & points.theta == theta & string(points.family) == inputs.sleeve_id,:);
        search = findSearch(searches,ar,theta);
        if height(rows) < 2
            gaps{end+1} = struct('aspect_ratio',ar,'theta',theta,'trace',trace,'reason',noBranch(search,ar)); %#ok<SAGROW>
            continue
        end
        if ~isfile(fullfile(root,path))
            gaps{end+1} = struct('aspect_ratio',ar,'theta',theta,'trace',trace, ...
                'reason','Fig. 13 has no stadium sleeve curve at this AR and angle.'); %#ok<SAGROW>
            continue
        end
        t = ev_read_table(path,root); [tv,keep] = unique(t{:,1}); te = t{keep,2};
        lo = max(min(rows.v),min(tv)); hi = min(max(rows.v),max(tv));
        if lo >= hi
            gaps{end+1} = struct('aspect_ratio',ar,'theta',theta,'trace',trace,'reason','No common V* range.'); %#ok<SAGROW>
            continue
        end
        grid = linspace(lo,hi,100);
        d = interp1u(rows.v,rows.energy*factor,grid) - interp1(tv,te,grid,'linear',NaN);
        key = matlab.lang.makeValidName(strrep(sprintf('fig13_AR%g_th%02d',ar,theta),'.','_'));
        metrics.(key) = struct('value',mean(d,'omitnan')/0.1,'reference',0,'unit','1','reference_unit','1');
        comparisons{end+1} = struct('metric',key,'aspect_ratio',ar,'theta',theta,'trace',trace,'v_from',lo,'v_to',hi, ...
            'mean_offset',mean(d,'omitnan'),'max_abs_offset',max(abs(d)),'ellipse_points',height(rows), ...
            'ellipse_v_from',min(rows.v),'ellipse_v_to',max(rows.v),'max_negative',max(rows.negative)); %#ok<SAGROW>
    end
end
result = struct('metrics',metrics,'comparisons',{comparisons},'gaps',{gaps},'searches',{searchRows(searches)}, ...
    'run_ids',{inputs.replay_pass_ids},'map_artifacts',inputs.artifacts,'method',['The connected-sleeve family ' ...
    'branch E*(V*) of the frozen elliptic map against the paper''s stadium sleeve traces (Fig. 13). Mean E* offset ' ...
    'over the common V* range in units of 0.1; a difference is a shape shift, not a pass/fail error. The trace ' ...
    'approval leaves some Fig. 13 curve identities unresolved, so a large offset can also be a curve-label error. ' ...
    'Where no branch exists the gap cites the sleeve search (searches) and its events.']);
ev_write_result('J-05',result,'matlab/ellipse_sleeves.m',root,true);
fprintf('J-05: %d comparisons, %d gaps\n',numel(comparisons),numel(gaps));

% J-06
inputs6 = ev_read_inputs('J-06',root); searches6 = inputs6.sleeve_searches;
if isstruct(searches6), searches6 = num2cell(searches6); end
rows6 = {}; with = []; without = [];
for k = 1:numel(inputs6.ars)
    ar = str2double(inputs6.ars{k}); s = findSearch(searches6,ar,10);
    branch = points(points.geometry == ar & points.theta == 10 & string(points.family) == inputs6.sleeve_id,:);
    exists = height(branch) >= 2;
    if exists, with(end+1) = ar; else, without(end+1) = ar; end %#ok<SAGROW>
    entry = struct('aspect_ratio',ar,'theta',10,'connected_sleeve',exists,'job','','state','','events','');
    if ~isempty(s), entry.job = s.job; entry.state = s.state; entry.events = strjoin(searchEvents(s),', '); end
    if exists, entry.v_from = min(branch.v); entry.v_to = max(branch.v); end
    rows6{end+1} = entry; %#ok<SAGROW>
end
largest = max([with -Inf]); first = min([without(without > largest) Inf]);
metrics6 = struct('largest_ar_connected',struct('value',largest,'reference',1.7,'unit','1','reference_unit','1'), ...
    'first_ar_without',struct('value',first,'reference',3.0,'unit','1','reference_unit','1'));
result = struct('metrics',metrics6,'aspect_ratios',{rows6},'run_ids',{inputs6.replay_pass_ids},'method',['At theta ' ...
    '10 deg, a connected sleeve exists at a solved AR when the frozen map holds an accepted sleeve branch there. ' ...
    'largest_ar_connected and first_ar_without bracket the limit on the solved grid (AR 1.1, 1.5, 2.0, 3.0; U-14); ' ...
    'the references are the paper''s stadium statement (section IV.B: a sleeve up to AR 1.7, none at 3.0). In the ' ...
    'ellipse every sleeve seed at AR >= 1.5 touches the wall (wall_touch): the film drains off the flat sides and the ' ...
    'liquid splits into the two end menisci (U-9), the derived split sleeve of P5-6.']);
ev_write_result('J-06',result,'matlab/ellipse_sleeves.m',root,true);
fprintf('J-06: connected sleeve to AR %g, none from AR %g\n',largest,first);

function s = findSearch(searches,ar,theta)
s = [];
for k = 1:numel(searches)
    if str2double(searches{k}.aspect_ratio) == ar && searches{k}.theta == theta, s = searches{k}; return, end
end
end
function e = searchEvents(s)
pts = s.points; if isstruct(pts), pts = num2cell(pts); end
e = {};
for k = 1:numel(pts)
    ev = pts{k}.events; if ischar(ev), ev = {ev}; end
    if iscell(ev), e = [e ev(:)']; end %#ok<AGROW>
end
e = unique(e);
end
function reason = noBranch(s,ar)
if isempty(s)
    reason = 'No sleeve search at this AR and angle (trimmed by U-15).'; return
end
reason = sprintf('No accepted connected-sleeve branch: search %s ended %s; its seeds report %s.', ...
    s.job,s.state,strjoin(searchEvents(s),', '));
if ar >= 1.5
    reason = [reason ' At AR >= 1.5 the film drains off the flats and splits (U-9).'];
else
    reason = [reason ' The seeds fold or touch the wall at this angle; Fig. 13 has no curve here either.'];
end
end
function rows = searchRows(searches)
rows = cell(1,numel(searches));
for k = 1:numel(searches)
    s = searches{k};
    rows{k} = struct('aspect_ratio',str2double(s.aspect_ratio),'theta',s.theta,'job',s.job,'state',s.state, ...
        'events',strjoin(searchEvents(s),', '));
end
end
function y = interp1u(x,v,q)
[x,keep] = unique(x); y = interp1(x,v(keep),q,'linear',NaN);
end
