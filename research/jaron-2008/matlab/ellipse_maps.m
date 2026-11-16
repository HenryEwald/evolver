% P5-1 to P5-6: the ellipse geometry, the existence ranges, the minimum-energy
% maps, the ellipse-versus-stadium boundary shift table, the side-seeded drops
% and the split sleeve against the plug.
% P5-1: a = pi/(2 E(m)), b = a/AR (perimeter 2 pi), A = pi a b, L_ref =
% sqrt(A/pi); 1/L_ref^2 checks the E*/energy factor the collector read from
% the engine.
% P5-2: each family's accepted V* range per AR and theta with the cause at
% each end (boundaries.csv; the split sleeve from derived-boundaries.csv).
% P5-5: where each side-seeded start went (class, negative modes, events).
% P5-3: winners.csv of the frozen map, as V* intervals of one winning family per
% AR and theta (the map figures are drawn by scripts/plot_ellipse_maps.py).
% P5-4: the signed shifts already computed by J-09..J-11 and T-3 (ellipse minus
% stadium trace), collected per AR and boundary.
% P5-6: above the end drop's largest accepted volume, the derived split sleeve
% (two end drops, CC-22) against the plug at equal V*.
clear functions
root = ev_project_root(mfilename('fullpath'));
inputs = ev_read_inputs('P5-3',root);
winners = ev_read_table(fullfile(inputs.map_folder,'winners.csv'),root);
points = ev_read_table(fullfile(inputs.map_folder,'points.csv'),root);
derived = ev_read_table(fullfile(inputs.map_folder,'derived-points.csv'),root);
names = containers.Map({inputs.end_id,inputs.side_id,inputs.plug_id,inputs.sleeve_id,'split_sleeve'}, ...
    {'end drop','side drop','plug','connected sleeve','split sleeve'});
thetas = [10 20 40 60 80];

% P5-3
metrics = struct(); intervals = {};
for k = 1:numel(inputs.ars)
    ar = str2double(inputs.ars{k});
    for theta = thetas
        w = sortrows(winners(winners.geometry == ar & winners.theta == theta,:),'v');
        if isempty(w), continue, end
        fam = string(w.family); start = 1;
        for i = 2:height(w)+1
            if i <= height(w) && fam(i) == fam(start), continue, end
            name = names(char(fam(start)));
            intervals{end+1} = struct('aspect_ratio',ar,'theta',theta,'family',name, ...
                'v_from',w.v(start),'v_to',w.v(i-1),'points',i-start,'ties',sum(w.tie(start:i-1))); %#ok<SAGROW>
            start = i;
        end
        metrics.(strrep(sprintf('AR%g_th%02d_switches',ar,theta),'.','_')) = struct('value',sum(fam(2:end) ~= fam(1:end-1)), ...
            'reference',0,'unit','1','reference_unit','1');
    end
end
result = struct('metrics',metrics,'intervals',{intervals},'run_ids',{inputs.replay_pass_ids}, ...
    'map_artifacts',inputs.artifacts,'method',['Runs of equal winning family in winners.csv (energy stage, CC-12) per AR ' ...
    'and theta on the 0.1 V* grid; *_switches counts the winner changes along V*. Only families with an accepted ' ...
    'branch at a volume compete there, so a gap in existence (task49-review.md) is a gap in the map.']);
ev_write_result('P5-3',result,'matlab/ellipse_maps.m',root,true);
fprintf('P5-3: %d intervals\n',numel(intervals));

% P5-4
inputs4 = ev_read_inputs('P5-4',root); rows = {}; metrics = struct();
for target = {'J-09','J-10','J-11','T-3'}
    r = jsondecode(fileread(fullfile(root,'data','results',[target{1} '.result.json'])));
    c = r.comparisons; if isstruct(c), c = num2cell(c); end
    for i = 1:numel(c)
        s = c{i};
        if isfield(s,'boundary'), boundary = s.boundary; ar = r.aspect_ratio; else, boundary = 'BC-plugmin (thesis Fig. 5.8)'; ar = s.aspect_ratio; end
        if isfield(s,'ellipse_volume'), e = s.ellipse_volume; st = s.stadium_volume; else, e = s.ellipse; st = s.stadium; end
        rows{end+1} = struct('aspect_ratio',ar,'boundary',boundary,'theta',s.theta,'ellipse',e,'stadium',st, ...
            'shift',e-st,'resolved',abs(e-st) >= 0.1,'source',target{1}); %#ok<SAGROW>
        metrics.(matlab.lang.makeValidName(sprintf('%s_AR%g_%s_th%02d',target{1},ar,boundary,s.theta))) = ...
            struct('value',(e-st)/0.1,'reference',0,'unit','1','reference_unit','1');
    end
end
result = struct('metrics',metrics,'shifts',{rows},'run_ids',{inputs4.replay_pass_ids},'map_artifacts',inputs4.artifacts, ...
    'method',['Ellipse (solved) minus stadium (traced) boundary volume per AR, boundary and theta, from the J-09..J-11 ' ...
    'and T-3 comparisons; resolved means |shift| >= 0.1 V*, the published-grid resolution (A-09). Gaps stay in those results.']);
ev_write_result('P5-4',result,'matlab/ellipse_maps.m',root,true);
fprintf('P5-4: %d shifts\n',numel(rows));

% P5-6
inputs6 = ev_read_inputs('P5-6',root); rows = {}; metrics = struct(); gaps = {};
for k = 1:numel(inputs6.ars)
    ar = str2double(inputs6.ars{k}); factor = inputs6.estar_per_energy.(matlab.lang.makeValidName(inputs6.ars{k}));
    for theta = thetas
        drop = points(points.geometry == ar & points.theta == theta & string(points.family) == inputs6.end_id,:);
        plug = points(points.geometry == ar & points.theta == theta & string(points.family) == inputs6.plug_id,:);
        split = derived(derived.geometry == ar & derived.theta == theta & string(derived.family) == "split_sleeve",:);
        sleeve = points(points.geometry == ar & points.theta == theta & string(points.family) == inputs6.sleeve_id,:);
        key = strrep(sprintf('AR%g_th%02d',ar,theta),'.','_');
        if isempty(drop) || height(split) < 2 || height(plug) < 2
            gaps{end+1} = struct('aspect_ratio',ar,'theta',theta,'reason','No end-drop, split-sleeve or plug branch (task49-review.md).'); %#ok<SAGROW>
            continue
        end
        vmax = max(drop.v); lo = max([vmax min(plug.v) min(split.v)]); hi = min(max(plug.v),max(split.v));
        if lo >= hi
            gaps{end+1} = struct('aspect_ratio',ar,'theta',theta,'reason',sprintf('Split sleeve and plug do not overlap above V* %.3g.',vmax)); %#ok<SAGROW>
            continue
        end
        grid = linspace(lo,hi,200);
        d = (interp1u(split.v,split.energy,grid) - interp1u(plug.v,plug.energy,grid))*factor;
        s = find(d(1:end-1).*d(2:end) < 0); cross = NaN;
        if ~isempty(s), j = s(1); cross = grid(j) - d(j)*(grid(j+1)-grid(j))/(d(j+1)-d(j)); end
        sleeveMax = NaN; if ~isempty(sleeve), sleeveMax = max(sleeve.v); end
        rows{end+1} = struct('aspect_ratio',ar,'theta',theta,'end_drop_vmax',vmax,'v_from',lo,'v_to',hi, ...
            'split_minus_plug_at_from',d(1),'split_minus_plug_at_to',d(end),'crossing',cross, ...
            'split_lower_fraction',mean(d < 0),'connected_sleeve_vmax',sleeveMax); %#ok<SAGROW>
        metrics.([key '_split_minus_plug']) = struct('value',mean(d),'reference',0,'unit','1','reference_unit','1');
    end
end
result = struct('metrics',metrics,'comparisons',{rows},'gaps',{gaps},'run_ids',{inputs6.replay_pass_ids}, ...
    'map_artifacts',inputs6.artifacts,'method',['E* of the derived split sleeve (two end drops of half the volume, CC-22) ' ...
    'minus the plug E* at equal V*, over the common V* range above the end drop''s largest accepted volume; ' ...
    '*_split_minus_plug is the mean (negative: the split sleeve is lower). connected_sleeve_vmax is the connected ' ...
    'sleeve''s largest accepted V* where it exists (AR 1.1 only; at AR >= 1.5 it drains to the split sleeve, U-9).']);
if ~isempty(gaps), result.status = 'partial'; end
ev_write_result('P5-6',result,'matlab/ellipse_maps.m',root,true);
fprintf('P5-6: %d comparisons, %d gaps\n',numel(rows),numel(gaps));

% P5-1
inputs1 = ev_read_inputs('P5-1',root); metrics = struct(); rows = {};
for k = 1:numel(inputs1.ars)
    ar = str2double(inputs1.ars{k}); m = 1-1/ar^2;
    [~,ee] = ellipke(m); a = pi/(2*ee); b = a/ar; area = pi*a*b; lref = sqrt(area/pi);
    [~,ep] = ellipke(m); perimeter = 4*a*ep;
    key = strrep(sprintf('AR%g',ar),'.','_');
    row = struct('aspect_ratio',ar,'a',a,'b',b,'area',area,'perimeter',perimeter,'l_ref',lref,'estar_factor',1/lref^2);
    metrics.([key '_perimeter']) = struct('value',perimeter,'reference',2*pi,'unit','1','reference_unit','1');
    name = matlab.lang.makeValidName(sprintf('%.1f',ar));
    if isfield(inputs1.estar_per_energy,name)
        row.engine_estar_factor = inputs1.estar_per_energy.(name);
        metrics.([key '_estar_factor']) = struct('value',row.engine_estar_factor,'reference',1/lref^2,'unit','1','reference_unit','1');
    end
    rows{end+1} = row; %#ok<SAGROW>
end
result = struct('metrics',metrics,'geometry',{rows},'method',['Closed form: a = pi/(2 E(1-1/AR^2)) so the perimeter ' ...
    'is 2 pi at every AR (equal perimeter with the stadium, A-08), b = a/AR, A = pi a b, L_ref = sqrt(A/pi). ' ...
    '*_estar_factor compares 1/L_ref^2 with the E*/energy ratio the engine reported (collector).']);
ev_write_result('P5-1',result,'matlab/ellipse_maps.m',root,true);
fprintf('P5-1: %d aspect ratios\n',numel(rows));

% P5-2
inputs2 = ev_read_inputs('P5-2',root);
bounds = ev_read_table(fullfile(inputs2.map_folder,'boundaries.csv'),root);
dbounds = ev_read_table(fullfile(inputs2.map_folder,'derived-boundaries.csv'),root);
rows = {}; metrics = struct();
for k = 1:numel(inputs2.ars)
    ar = str2double(inputs2.ars{k});
    for theta = thetas
        for fam = {inputs2.end_id,inputs2.side_id,inputs2.plug_id,inputs2.sleeve_id,'split_sleeve'}
            if strcmp(fam{1},'split_sleeve'), p = derived; b = dbounds; else, p = points; b = bounds; end
            p = p(p.geometry == ar & p.theta == theta & string(p.family) == fam{1},:);
            b = b(b.geometry == ar & b.theta == theta & string(b.family) == fam{1},:);
            if isempty(p), continue, end
            lo = min(p.v); hi = max(p.v);
            [~,i] = min(abs(b.v_ok - lo)); [~,j] = min(abs(b.v_ok - hi));
            causeLo = ''; causeHi = '';
            if ~isempty(b) && abs(b.v_ok(i)-lo) < 1e-6 && b.v_fail(i) <= b.v_ok(i), causeLo = char(b.cause(i)); end
            if ~isempty(b) && abs(b.v_ok(j)-hi) < 1e-6 && b.v_fail(j) >= b.v_ok(j), causeHi = char(b.cause(j)); end
            name = names(fam{1});
            rows{end+1} = struct('aspect_ratio',ar,'theta',theta,'family',name,'v_low',lo,'cause_low',causeLo, ...
                'v_high',hi,'cause_high',causeHi,'points',height(p)); %#ok<SAGROW>
            key = matlab.lang.makeValidName(sprintf('AR%g_th%02d_%s',ar,theta,name));
            metrics.([key '_low']) = struct('value',lo,'reference',0,'unit','1','reference_unit','1');
            metrics.([key '_high']) = struct('value',hi,'reference',0,'unit','1','reference_unit','1');
        end
    end
end
result = struct('metrics',metrics,'ranges',{rows},'run_ids',{inputs2.replay_pass_ids},'map_artifacts',inputs2.artifacts, ...
    'method',['Accepted V* range of each family per AR and theta from the map points, with the boundary cause at ' ...
    'each end where a boundary sits there (range_end: the searched range ended; empty: the branch was not ' ...
    'continued further). The split sleeve range is derived from the end drop (two drops of half the volume, CC-22). ' ...
    'Unresolved cases are listed in the review (task49-review.md).'],'review',inputs2.review);
ev_write_result('P5-2',result,'matlab/ellipse_maps.m',root,true);
fprintf('P5-2: %d ranges\n',numel(rows));

% P5-5
inputs5 = ev_read_inputs('P5-5',root); rows = {}; metrics = struct();
searches = inputs5.side_searches; if isstruct(searches), searches = num2cell(searches); end
for k = 1:numel(searches)
    s = searches{k}; pts = s.points; if isstruct(pts), pts = num2cell(pts); end
    negative = cellfun(@(q) q.negative,pts); classes = cellfun(@(q) string(q.cls),pts);
    rows{end+1} = struct('aspect_ratio',str2double(s.aspect_ratio),'theta',s.theta,'job',s.job,'state',s.state, ...
        'starts',numel(pts),'unstable_starts',sum(negative > 0),'classes',strjoin(unique(classes),', ')); %#ok<SAGROW>
    key = strrep(sprintf('AR%s_th%02d',s.aspect_ratio,s.theta),'.','_');
    metrics.([key '_unstable_fraction']) = struct('value',mean(negative > 0),'reference',0,'unit','1','reference_unit','1');
end
result = struct('metrics',metrics,'side_drops',{rows},'run_ids',{inputs5.replay_pass_ids}, ...
    'method',['Each side-seeded drop search (the latest per AR and theta): how many starts converged with a negative ' ...
    'eigenvalue (unstable at the side) and which classes they reached. U-8: a drop on the flat side either moves ' ...
    'to the major-axis end, where the end-drop family holds it, or is unstable at the side.']);
ev_write_result('P5-5',result,'matlab/ellipse_maps.m',root,true);
fprintf('P5-5: %d searches\n',numel(rows));

function y = interp1u(x,v,q)
[x,keep] = unique(x); y = interp1(x,v(keep),q,'linear',NaN);
end
