% J-05 and J-06: connected sleeves in the elliptic tube (Task 48, trimmed by
% U-15). The sleeve searches ran in the Task 49 batches; the collector freezes
% the latest search per AR and theta (sleeve_searches) next to the map.
% J-05: the accepted sleeve branch E*(V*) of the frozen map against the
% circular annulus oracle (review RV-04); paper Fig. 13 is offset from the
% annulus at AR 1.01, so its offsets are recorded as a property of the figure.
% J-06: at theta 10 deg, the largest solved AR with a connected sleeve and the
% first without one, against the paper's stadium statement (to AR 1.7, not 3.0).
clear functions
root = ev_project_root(mfilename('fullpath'));
inputs = ev_read_inputs('J-05',root);
points = ev_read_table(fullfile(inputs.map_folder,'points.csv'),root);
searches = inputs.sleeve_searches; if isstruct(searches), searches = num2cell(searches); end

% J-05
metrics = struct(); comparisons = {}; gaps = {}; figure13 = {};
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
        % Reference: the axisymmetric annulus in a circular tube (G-CC5 oracle),
        % which AR 1.1 should approach (review RV-04).
        grid = linspace(min(rows.v),max(rows.v),15); oracle = arrayfun(@(v) annulusE(v,theta),grid);
        d = interp1u(rows.v,rows.energy*factor,grid) - oracle;
        key = matlab.lang.makeValidName(strrep(sprintf('oracle_AR%g_th%02d',ar,theta),'.','_'));
        metrics.(key) = struct('value',mean(d,'omitnan')/0.1,'reference',0,'unit','1','reference_unit','1');
        comparisons{end+1} = struct('metric',key,'aspect_ratio',ar,'theta',theta,'reference','circular annulus (G-CC5 oracle)', ...
            'v_from',min(rows.v),'v_to',max(rows.v),'mean_offset',mean(d,'omitnan'),'max_abs_offset',max(abs(d)), ...
            'ellipse_points',height(rows),'max_negative',max(rows.negative)); %#ok<SAGROW>
        % Paper Fig. 13 at the same AR, kept as a property of the figure: its
        % AR 1.01 curves sit 0.5-0.75 E* below the circular annulus (review RV-04).
        if isfile(fullfile(root,path))
            t = ev_read_table(path,root); [tv,keep] = unique(t{:,1}); te = t{keep,2};
            lo = max(min(rows.v),min(tv)); hi = min(max(rows.v),max(tv));
            if lo < hi
                g = linspace(lo,hi,100); f = interp1u(rows.v,rows.energy*factor,g) - interp1(tv,te,g,'linear',NaN);
                figure13{end+1} = struct('aspect_ratio',ar,'theta',theta,'trace',trace,'v_from',lo,'v_to',hi, ...
                    'mean_offset',mean(f,'omitnan'),'max_abs_offset',max(abs(f))); %#ok<SAGROW>
            end
        end
    end
end
% The same figure property at AR 1.01, where the stadium is a circle to four digits.
for theta = [10 15 20 25 30 35 40 45]
    trace = sprintf('paper-fig13-AR1.01-theta%d',theta); path = fullfile('figures',trace,'trace.csv');
    if ~isfile(fullfile(root,path)), continue, end
    t = ev_read_table(path,root); [tv,keep] = unique(t{:,1}); te = t{keep,2};
    g = linspace(min(tv),max(tv),12); f = interp1(tv,te,g) - arrayfun(@(v) annulusE(v,theta),g);
    figure13{end+1} = struct('aspect_ratio',1.01,'theta',theta,'trace',trace,'v_from',min(tv),'v_to',max(tv), ...
        'mean_offset',mean(f,'omitnan'),'max_abs_offset',max(abs(f)),'against','circular annulus'); %#ok<SAGROW>
end
result = struct('metrics',metrics,'comparisons',{comparisons},'gaps',{gaps},'figure13',{figure13}, ...
    'searches',{searchRows(searches)},'run_ids',{inputs.replay_pass_ids},'map_artifacts',inputs.artifacts, ...
    'method',['The connected-sleeve family branch E*(V*) of the frozen elliptic map against the axisymmetric annulus ' ...
    'in a circular tube (the G-CC5 oracle, which AR 1.1 should approach): mean E* offset in units of 0.1. Paper ' ...
    'Fig. 13 is not used as the reference (review RV-04): at AR 1.01, where the stadium is a circle, its curves lie ' ...
    '0.5-0.75 E* below the annulus over the whole volume range (figure13 lists both offsets). The AR 1.1, 20 deg ' ...
    'branch has negative modes on 7 of 8 points and is not a clean branch (RV-08). Where no branch exists the gap ' ...
    'cites the sleeve search (searches) and its events.']);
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
    entry.tested_v_max = NaN;
    if ~isempty(s)
        entry.job = s.job; entry.state = s.state; entry.events = strjoin(searchEvents(s),', ');
        vols = searchVolumes(s); entry.tested_volumes = vols;
        if ~isempty(vols), entry.tested_v_max = max(vols); end
    end
    if exists, entry.v_from = min(branch.v); entry.v_to = max(branch.v); end
    rows6{end+1} = entry; %#ok<SAGROW>
end
largest = max([with -Inf]); first = min([without(without > largest) Inf]);
% The stadium annulus at AR 1.5 exists only above V* 3.26 at 10 deg (paper Fig. 16
% traces GF/IF, review RV-05), so a search that tried only lower volumes
% leaves the comparison untested.
tested = NaN; for k = 1:numel(rows6), if rows6{k}.aspect_ratio == first, tested = rows6{k}.tested_v_max; end, end
if isfinite(first) && tested <= 3.26
    finding = sprintf(['Not established: at AR %g the connected sleeve was tried only up to V* %g, below the ' ...
        'stadium annulus''s lower limit V* 3.26 at AR 1.5 (review RV-05). The supported statement is that no ' ...
        'connected sleeve was found at AR %g for V* <= %g.'],first,tested,first,tested);
elseif isfinite(first)
    finding = sprintf(['At AR %g no connected sleeve was found at any V* tried, up to %g: every seed drains off the ' ...
        'flatter sides until the film touches the wall (review RV-05). That covers most of the stadium annulus range ' ...
        'at AR 1.5 (V* 3.26-5.63 at 10 deg, 2.91-5.60 at 20 deg), so the ellipse loses the connected sleeve at a ' ...
        'lower AR than the stadium (1.1 to 1.5, against 1.7).'],first,tested);
else
    finding = 'A connected sleeve exists at every solved AR.';
end
metrics6 = struct('largest_ar_connected',struct('value',largest,'reference',1.7,'unit','1','reference_unit','1'), ...
    'first_ar_without',struct('value',first,'reference',3.0,'unit','1','reference_unit','1'));
result = struct('metrics',metrics6,'aspect_ratios',{rows6},'finding',finding,'run_ids',{inputs6.replay_pass_ids},'method',['At theta ' ...
    '10 deg, a connected sleeve exists at a solved AR when the frozen map holds an accepted sleeve branch there. ' ...
    'largest_ar_connected and first_ar_without bracket the limit on the solved grid (AR 1.1, 1.5, 2.0, 3.0; U-14); ' ...
    'the references are the paper''s stadium statement (section IV.B: a sleeve up to AR 1.7, none at 3.0). In the ' ...
    'ellipse every sleeve seed at AR >= 1.5 tried so far touches the wall (wall_touch): the film drains off the flat ' ...
    'sides and the liquid splits into the two end menisci (U-9), the derived split sleeve of P5-6. tested_v_max is the ' ...
    'largest seed or point volume of the search; finding says whether that reaches the stadium annulus range.']);
ev_write_result('J-06',result,'matlab/ellipse_sleeves.m',root,true);
fprintf('J-06: connected sleeve to AR %g, none from AR %g\n',largest,first);

function s = findSearch(searches,ar,theta)
s = [];
for k = 1:numel(searches)
    if str2double(searches{k}.aspect_ratio) == ar && searches{k}.theta == theta, s = searches{k}; return, end
end
end
function v = searchVolumes(s)
% Every V* tried for the case: the latest search and the earlier ones.
v = [];
pts = s.points; if isstruct(pts), pts = num2cell(pts); end
v = [v reshape(cellfun(@(q) q.v,pts),1,[])];
if isfield(s,'earlier_searches')
    earlier = s.earlier_searches; if isstruct(earlier), earlier = num2cell(earlier); end
    for k = 1:numel(earlier)
        p = earlier{k}.points; if isstruct(p), p = num2cell(p); end
        if ~isempty(p), v = [v reshape(cellfun(@(q) q.v,p),1,[])]; end %#ok<AGROW>
    end
end
v = unique(v);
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
function e = annulusE(volume,theta)
% Lowest energy of the axisymmetric annulus (connected sleeve) in a circular
% tube of radius 1 (L_ref = 1, so this is E*), the G-CC5 oracle: the free
% surface is a Delaunay profile r(z) with constant mean curvature k/2, inner
% radius r0, meeting the wall at theta. NaN where no annulus holds the volume.
t = deg2rad(theta); grid = linspace(0.01,0.999,500); vols = NaN(size(grid));
for i = 1:numel(grid), [vols(i),~] = annulusState(grid(i),t); end
e = NaN;
for i = 1:numel(grid)-1
    if isfinite(vols(i)) && isfinite(vols(i+1)) && (vols(i)-volume)*(vols(i+1)-volume) <= 0
        r0 = fzero(@(r) annulusState(r,t)-volume,[grid(i) grid(i+1)],optimset('TolX',1e-13));
        [~,energy] = annulusState(r0,t); e = min([e energy]);
    end
end
end
function [v,energy] = annulusState(r0,t)
k = 2*(cos(t)-r0)/(1-r0^2); c = r0 - k*r0^2/2; cosphi = @(r) (k*r.^2/2 + c)./r;
x = linspace(r0,1,400); if any(abs(cosphi(x(2:end))) > 1), v = NaN; energy = NaN; return, end
r = @(s) r0 + (1-r0)*s.^2; dr = @(s) 2*(1-r0)*s;
sp = @(s) sqrt(max(1 - cosphi(r(s)).^2,1e-300));
z = integral(@(s) cosphi(r(s))./sp(s).*dr(s),0,1);
v = integral(@(s) 2*pi*(1 - r(s).^2).*cosphi(r(s))./sp(s).*dr(s),0,1);
area = integral(@(s) 4*pi*r(s).*dr(s)./sp(s),0,1);
energy = area - cos(t)*2*pi*2*z;
end
