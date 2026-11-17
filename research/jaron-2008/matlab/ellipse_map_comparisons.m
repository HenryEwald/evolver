% J-08, J-09, J-10, J-11, J-12, T-3, T-4, T-5: elliptic existence and energy against
% Jaron's stadium traces (paper Figs. 15-17) and thesis Figs. 5.8-5.10.
% Compare targets (review gates): signed differences in units of the A-09
% 0.1 V* published-grid resolution; the ellipse is solved, the stadium traced
% (A-08), so a difference is a shape shift (P5-4), not a pass/fail error.
clear functions
root = ev_project_root(mfilename('fullpath'));
base = ev_read_inputs('J-09',root);
points = ev_read_table(fullfile(base.map_folder,'points.csv'),root);
bounds = ev_read_table(fullfile(base.map_folder,'boundaries.csv'),root);
thetas = [10 20 40 60 80];
plugMin = struct(); plugE = struct();
for target = {'J-09','J-10','J-11'}
    inputs = ev_read_inputs(target{1},root); ar = str2double(inputs.ar);
    metrics = struct(); comparisons = {}; gaps = {};
    for theta = thetas
        [vmin,emin,why] = plugLimit(points,bounds,inputs,ar,theta);
        key = sprintf('AR%g_th%02d',ar,theta);
        plugMin.(strrep(key,'.','_')) = vmin; plugE.(strrep(key,'.','_')) = emin;
        [dmax,dcause] = dropMax(points,bounds,inputs,ar,theta);
        pairs = {'BC-plugmin',vmin; 'side-plug',sidePlug(points,inputs,ar,theta); ...
                 'endcap-side',classChange(bounds,inputs,ar,theta); 'DEF-dropmax',dmax};
        for j = 1:size(pairs,1)
            trace = [inputs.figure '-' pairs{j,1}]; value = pairs{j,2};
            if strcmp(pairs{j,1},'DEF-dropmax')   % review RV-07: the side droplet's maximum-volume curve
                [reference,trace] = firstTrace(root,inputs.def_traces,theta);
            else
                reference = traceAt(root,trace,theta);
            end
            name = matlab.lang.makeValidName(sprintf('%s_th%02d',pairs{j,1},theta));
            if ~isfinite(value) || ~isfinite(reference)
                reason = gapReason(value,reference,why);
                if strcmp(pairs{j,1},'endcap-side') && ~isfinite(value)
                    reason = 'No class_change on the end-drop branch at this angle.';
                elseif strcmp(pairs{j,1},'DEF-dropmax') && isempty(inputs.def_traces)
                    reason = 'This figure has no side-droplet maximum-volume (DEF) curve.';
                elseif strcmp(pairs{j,1},'DEF-dropmax') && strcmp(dcause,'no branch')
                    reason = 'No end-drop branch at this angle.';
                elseif strcmp(pairs{j,1},'DEF-dropmax') && ~isfinite(value)
                    reason = sprintf('The end-drop branch ends at %s, not at a limit (stadium DEF: V* %.3g).',dcause,reference);
                end
                gaps{end+1} = struct('boundary',pairs{j,1},'theta',theta,'trace',trace,'reason',reason); %#ok<SAGROW>
                continue
            end
            metrics.(name) = struct('value',(value-reference)/0.1,'reference',0,'unit','1','reference_unit','1');
            comparisons{end+1} = struct('metric',name,'theta',theta,'boundary',pairs{j,1}, ...
                'ellipse_volume',value,'stadium_volume',reference,'shift',value-reference,'trace',trace, ...
                'definition',definition(pairs{j,1},ar,dcause)); %#ok<SAGROW>
        end
    end
    result = struct('metrics',metrics,'comparisons',{comparisons},'gaps',{gaps}, ...
        'aspect_ratio',ar,'run_ids',{inputs.replay_pass_ids},'map_artifacts',inputs.artifacts, ...
        'method',['Ellipse (solved) against Jaron''s stadium (traced) at equal AR and perimeter (A-08). ' ...
        'BC-plugmin: lowest accepted plug volume. side-plug: equal-energy crossing of a drop branch and the plug ' ...
        'branch. At AR 1.1 the stadium line is the side droplet''s maximum volume in Jaron''s model (paper IV.C.1), ' ...
        'not an energy crossing, so that shift is not like for like (review RV-03; see definition). endcap-side: a ' ...
        'geometric transition, the end-drop family''s class_change (contact line leaves the end) against the stadium ' ...
        'line where the contact line leaves the cap (paper IV.A.2; review RV-02); its position depends on where the ' ...
        'ellipse''s "end" is taken to stop. DEF-dropmax: the end drop''s largest accepted volume against the side ' ...
        'droplet''s maximum-volume curve DEF (review RV-07), only where the branch ends at a terminal event. ' ...
        'Shifts in units of 0.1 V* (A-09).']);
    if ~isempty(gaps), result.status = 'partial'; end
    ev_write_result(target{1},result,'matlab/ellipse_map_comparisons.m',root,true);
    fprintf('%s: %d metrics, %d gaps\n',target{1},numel(fieldnames(metrics)),numel(gaps));
end
% T-3 and T-4: plug minimum volume and energy against the thesis traces.
for target = {'T-3','T-4'}
    inputs = ev_read_inputs(target{1},root); metrics = struct(); comparisons = {}; gaps = {};
    for k = 1:numel(inputs.ars)
        ar = str2double(inputs.ars{k});
        if strcmp(target{1},'T-3'), trace = sprintf('thesis-fig5.8-AR%.1f',ar); else, trace = sprintf('thesis-fig5.9-AR%.1f',ar); end
        for theta = thetas
            key = strrep(sprintf('AR%g_th%02d',ar,theta),'.','_');
            if strcmp(target{1},'T-3'), value = plugMin.(key); scale = 0.1; else, value = plugE.(key)/2; scale = 0.1; end   % D-08: Fig. 5.9 is one meniscus
            reference = traceAt(root,trace,theta);
            if ~isfinite(value) || ~isfinite(reference)
                gaps{end+1} = struct('aspect_ratio',ar,'theta',theta,'trace',trace,'reason',gapReason(value,reference,'')); %#ok<SAGROW>
                continue
            end
            metrics.(key) = struct('value',(value-reference)/scale,'reference',0,'unit','1','reference_unit','1');
            comparisons{end+1} = struct('metric',key,'aspect_ratio',ar,'theta',theta,'ellipse',value, ...
                'stadium',reference,'shift',value-reference,'trace',trace); %#ok<SAGROW>
        end
    end
    result = struct('metrics',metrics,'comparisons',{comparisons},'gaps',{gaps},'run_ids',{inputs.replay_pass_ids}, ...
        'map_artifacts',inputs.artifacts,'method',['Plug minimum volume (T-3) and the E* at that volume (T-4) from the ' ...
        'production elliptic map, against thesis Figs. 5.8 and 5.9 (stadium). T-4 compares E*/2 with Fig. 5.9, which plots one meniscus of the symmetric plug model (D-08). Shifts in units of 0.1.']);
    if ~isempty(gaps), result.status = 'partial'; end
    ev_write_result(target{1},result,'matlab/ellipse_map_comparisons.m',root,true);
    fprintf('%s: %d metrics, %d gaps\n',target{1},numel(fieldnames(metrics)),numel(gaps));
end
% T-5: the plug E-V line. In any prism tube the plug energy above V_min is
% E = E_min - cos(theta)*P*(V - V_min)/A (D-09), so dE*/dV* = -cos(theta)*P/(L*A/L^2)
% with L = sqrt(A/pi) the report length; the ellipse here has P = 2*pi.
inputs = ev_read_inputs('T-5',root); metrics = struct(); comparisons = {}; gaps = {};
for k = 1:numel(inputs.ars)
    ar = str2double(inputs.ars{k}); factor = inputs.estar_per_energy.(matlab.lang.makeValidName(inputs.ars{k}));
    [~,ee] = ellipke(1-1/ar^2); a = pi/(2*ee); b = a/ar; law = 2*pi/(pi*a*b)/sqrt(factor);
    trace = sprintf('thesis-fig5.10-AR%g',ar);
    for theta = thetas
        key = strrep(sprintf('AR%g_th%02d',ar,theta),'.','_');
        rows = points(points.geometry == ar & points.theta == theta & string(points.family) == inputs.plug_id,:);
        vmin = plugMin.(key);
        if ~isfinite(vmin) || height(rows) < 3
            gaps{end+1} = struct('aspect_ratio',ar,'theta',theta,'trace',trace,'reason','No resolved plug branch (task49-review.md).'); %#ok<SAGROW>
            continue
        end
        keep = rows.v >= vmin + 0.3; v = rows.v(keep); e = rows.energy(keep)*factor;
        fit = polyfit(v,e,1); expected = -cosd(theta)*law;
        figure_path = fullfile('figures',sprintf('%s-theta%d',trace,theta),'trace.csv');
        if ~isfile(fullfile(root,figure_path))
            gaps{end+1} = struct('aspect_ratio',ar,'theta',theta,'trace',trace,'reason','No Fig. 5.10 trace at this angle.'); %#ok<SAGROW>
            continue
        end
        t = ev_read_table(figure_path,root); line = polyfit(t{:,1},t{:,2},1);
        lo = max(min(v),min(t{:,1})); hi = min(max(v),max(t{:,1})); grid = linspace(lo,hi,50);
        offset = mean(polyval(fit,grid) - polyval(line,grid));
        metrics.([key '_slope']) = struct('value',(fit(1)-expected)/abs(expected),'reference',0,'unit','1','reference_unit','1');
        metrics.([key '_line']) = struct('value',offset/0.1,'reference',0,'unit','1','reference_unit','1');
        comparisons{end+1} = struct('metric',key,'aspect_ratio',ar,'theta',theta,'points',numel(v), ...
            'v_from',min(v),'v_to',max(v),'slope',fit(1),'prism_law_slope',expected, ...
            'fit_rms',sqrt(mean((e-polyval(fit,v)).^2)),'stadium_slope',line(1),'mean_offset',offset,'trace',[trace sprintf('-theta%d',theta)]); %#ok<SAGROW>
    end
end
result = struct('metrics',metrics,'comparisons',{comparisons},'gaps',{gaps},'run_ids',{inputs.replay_pass_ids}, ...
    'map_artifacts',inputs.artifacts,'method',['Straight-line fit of the elliptic plug branch E*(V*) for V* >= V_min + 0.3, ' ...
    'against the prism plug law dE*/dV* = -cos(theta) P/(L A/L^2) (D-09; *_slope, relative) and against the straight ' ...
    'thesis Fig. 5.10 trace (stadium; *_line, mean E* offset over the common V* range in units of 0.1). Fig. 5.10 plots ' ...
    'the full plug E*, not one meniscus (its slopes equal -cos(theta) P/sqrt(pi A) of the stadium to 0.1%).']);
if ~isempty(gaps), result.status = 'partial'; end
ev_write_result('T-5',result,'matlab/ellipse_map_comparisons.m',root,true);
fprintf('T-5: %d metrics, %d gaps\n',numel(fieldnames(metrics)),numel(gaps));
% J-08: the end-drop E*(V*) branch against the paper's side-droplet traces
% (Fig. 11: Jaron's side droplet wets one end cap and both flats, which is the
% campaign's end drop; review RV-01), at each solved AR and theta that has a
% trace. Mean E* offset over the common V* range. Fig. 10 is the flat droplet
% (deferred J-07).
inputs = ev_read_inputs('J-08',root); metrics = struct(); comparisons = {}; gaps = {};
for k = 1:numel(inputs.ars)
    ar = str2double(inputs.ars{k}); factor = inputs.estar_per_energy.(matlab.lang.makeValidName(inputs.ars{k}));
    for theta = thetas
        rows = points(points.geometry == ar & points.theta == theta & string(points.family) == inputs.end_id,:);
        for fig = {'paper-fig11'}   % Fig. 10 is the flat droplet, deferred target J-07 (review RV-01, D-28)
            trace = sprintf('%s-AR%g-theta%d',fig{1},ar,theta); path = fullfile('figures',trace,'trace.csv');
            if ~isfile(fullfile(root,path)), continue, end
            key = matlab.lang.makeValidName(strrep(sprintf('%s_AR%g_th%02d',strrep(fig{1},'paper-',''),ar,theta),'.','_'));
            if height(rows) < 2
                gaps{end+1} = struct('aspect_ratio',ar,'theta',theta,'trace',trace,'reason','No resolved end-drop branch (task49-review.md).'); %#ok<SAGROW>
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
            metrics.(key) = struct('value',mean(d,'omitnan')/0.1,'reference',0,'unit','1','reference_unit','1');
            comparisons{end+1} = struct('metric',key,'aspect_ratio',ar,'theta',theta,'trace',trace,'v_from',lo,'v_to',hi, ...
                'mean_offset',mean(d,'omitnan'),'max_abs_offset',max(abs(d)),'ellipse_points',height(rows)); %#ok<SAGROW>
        end
    end
end
result = struct('metrics',metrics,'comparisons',{comparisons},'gaps',{gaps},'run_ids',{inputs.replay_pass_ids}, ...
    'map_artifacts',inputs.artifacts,'method',['The elliptic end-drop family branch E*(V*) (the side-seeded drop migrates ' ...
    'to the end in the ellipse, U-8) against the paper''s stadium side-droplet traces (Fig. 11; Jaron''s side droplet is ' ...
    'the campaign''s end drop, review RV-01). Fig. 10 is the flat droplet and belongs to the deferred J-07. ' ...
    'Mean E* offset over the common V* range in units of 0.1; a difference is a shape shift, not a pass/fail error.']);
if ~isempty(gaps), result.status = 'partial'; end
ev_write_result('J-08',result,'matlab/ellipse_map_comparisons.m',root,true);
fprintf('J-08: %d metrics, %d gaps\n',numel(fieldnames(metrics)),numel(gaps));

% J-12: paper IV.C.1, "A droplet in a tube with AR = 1.1 is always lower energy
% than the plug." Over the V* range where both the end drop (Jaron's side
% droplet, review RV-01) and the plug exist, the volume above which the plug is
% lower. A finite value means the statement is false in the ellipse (RV-03).
inputs = ev_read_inputs('J-12',root); ar = str2double(inputs.ar); metrics = struct(); comparisons = {};
factor = inputs.estar_per_energy.(matlab.lang.makeValidName(inputs.ar));
for theta = thetas
    p = points(points.geometry == ar & points.theta == theta,:);
    drop = p(string(p.family) == inputs.end_id,:); plug = p(string(p.family) == inputs.plug_id,:);
    lo = max(min(drop.v),min(plug.v)); hi = min(max(drop.v),max(plug.v));
    grid = linspace(lo,hi,400); d = (interp1u(plug.v,plug.energy,grid) - interp1u(drop.v,drop.energy,grid))*factor;
    first = find(d < 0,1); cross = NaN; if ~isempty(first), cross = grid(first); end
    key = sprintf('plug_lower_from_th%02d',theta);
    metrics.(key) = struct('value',cross,'reference',NaN,'unit','V*','reference_unit','V*');
    comparisons{end+1} = struct('metric',key,'theta',theta,'common_from',lo,'common_to',hi,'plug_lower_from',cross, ...
        'plug_minus_drop_at_top',d(end),'statement_holds',isnan(cross)); %#ok<SAGROW>
end
holds = all(cellfun(@(c) c.statement_holds,comparisons));
result = struct('metrics',metrics,'comparisons',{comparisons},'statement_holds',holds,'run_ids',{inputs.replay_pass_ids}, ...
    'map_artifacts',inputs.artifacts,'method',['Paper IV.C.1 states that at AR 1.1 the droplet is always lower in energy ' ...
    'than the plug. Over the common V* range of the elliptic end drop (Jaron''s side droplet, review RV-01) and the plug, ' ...
    'plug_lower_from is the smallest V* at which the plug E* is lower (NaN: never). In the paper the side-droplet model ' ...
    'ends where its contact line reaches the second end cap (IV.A.3), which is why the plug is the minimum there; the ' ...
    'elliptic drop continues past that point (review RV-03).']);
ev_write_result('J-12',result,'matlab/ellipse_map_comparisons.m',root,true);
fprintf('J-12: statement holds = %d\n',holds);

function [vmin,emin,why] = plugLimit(points,bounds,inputs,ar,theta)
why = '';
rows = points(points.geometry == ar & points.theta == theta & string(points.family) == inputs.plug_id,:);
b = bounds(bounds.geometry == ar & bounds.theta == theta & string(bounds.family) == inputs.plug_id & ...
    bounds.v_fail < bounds.v_ok & ismember(string(bounds.cause),["self_proximity","loop_proximity"]),:);
if isempty(rows) || isempty(b), vmin = NaN; emin = NaN; why = 'No resolved plug limit (task49-review.md).'; return, end
vmin = max(b.v_ok);
[~,i] = min(abs(rows.v - vmin)); emin = rows.energy(i)*inputs.estar_per_energy.(matlab.lang.makeValidName(sprintf('%.1f',ar)));
end
function value = sidePlug(points,inputs,ar,theta)
value = NaN; p = points(points.geometry == ar & points.theta == theta,:);
plug = p(string(p.family) == inputs.plug_id,:); if height(plug) < 2, return, end
crossings = [];
for drop = [string(inputs.end_id) string(inputs.side_id)]
    d = p(string(p.family) == drop,:); if height(d) < 2, continue, end
    lo = max(min(d.v),min(plug.v)); hi = min(max(d.v),max(plug.v)); if lo >= hi, continue, end
    grid = linspace(lo,hi,400);
    diffs = interp1u(d.v,d.energy,grid) - interp1u(plug.v,plug.energy,grid);
    s = find(diffs(1:end-1).*diffs(2:end) < 0);
    for k = s, crossings(end+1) = grid(k) - diffs(k)*(grid(k+1)-grid(k))/(diffs(k+1)-diffs(k)); end %#ok<AGROW>
end
if ~isempty(crossings), value = min(crossings); end
end
function value = classChange(bounds,inputs,ar,theta)
b = bounds(bounds.geometry == ar & bounds.theta == theta & string(bounds.family) == inputs.end_id & string(bounds.cause) == "class_change",:);
if isempty(b), value = NaN; else, value = (b.v_ok(1)+b.v_fail(1))/2; end
end
function [value,cause] = dropMax(points,bounds,inputs,ar,theta)
% Largest accepted end-drop volume and the cause that ends the branch there.
value = NaN; cause = 'no branch';
rows = points(points.geometry == ar & points.theta == theta & string(points.family) == inputs.end_id,:);
if height(rows) < 2, return, end
top = max(rows.v);
b = bounds(bounds.geometry == ar & bounds.theta == theta & string(bounds.family) == inputs.end_id & ...
    abs(bounds.v_ok - top) < 1e-6 & bounds.v_fail > bounds.v_ok,:);
if isempty(b), cause = 'range_end'; else, cause = char(b.cause(1)); end
if ~ismember(string(cause),["range_end","state_jump"]) && ar ~= 3, value = top; end
if ar == 3, cause = [cause ' (AR 3.0: where the computation stopped, review RV-07)']; end
end
function [value,name] = firstTrace(root,names,theta)
value = NaN; name = ''; if ischar(names), names = {names}; end
for k = 1:numel(names)
    v = traceAt(root,names{k},theta);
    if isfinite(v), value = v; name = names{k}; return, end
end
if ~isempty(names), name = strjoin(names,','); end
end
function text = definition(boundary,ar,cause)
text = '';
if strcmp(boundary,'side-plug') && ar == 1.1
    text = 'stadium: existence limit of the side-droplet model (paper IV.C.1); ellipse: energy crossing (review RV-03)';
elseif strcmp(boundary,'endcap-side')
    text = 'geometric transition: ellipse class_change against the stadium cap edge (review RV-02)';
elseif strcmp(boundary,'DEF-dropmax')
    text = ['ellipse end-drop maximum (' cause ') against the stadium DEF curve (review RV-07)'];
end
end
function y = interp1u(x,v,q)
[x,keep] = unique(x); y = interp1(x,v(keep),q,'linear',NaN);
end
function value = traceAt(root,name,theta)
path = fullfile(root,'figures',name,'trace.csv'); if ~isfile(path), value = NaN; return, end
table = ev_read_table(fullfile('figures',name,'trace.csv'),root);
if strcmp(table.Properties.VariableUnits{1},'deg'), angle = table{:,1}; volume = table{:,2};
else, volume = table{:,1}; angle = table{:,2}; end
[x,~,group] = unique(angle); y = accumarray(group,volume,[],@mean);
value = interp1(x,y,theta,'linear',NaN);
end
function text = gapReason(value,reference,why)
if ~isfinite(value) && ~isempty(why), text = why;
elseif ~isfinite(value), text = 'No resolved elliptic value at this angle.';
else, text = 'Outside the traced domain.'; end
end
