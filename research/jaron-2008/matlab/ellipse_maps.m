% P5-3, P5-4, P5-6: the elliptic minimum-energy maps, the ellipse-versus-stadium
% boundary shift table and the split sleeve against the plug.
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

function y = interp1u(x,v,q)
[x,keep] = unique(x); y = interp1(x,v(keep),q,'linear',NaN);
end
