% J-03: production circular map against both publications, with fixed A-09/A-10.
clear functions
root = ev_project_root(mfilename('fullpath')); inputs = ev_read_inputs('J-03',root);
points = ev_read_table(fullfile(inputs.map_folder,'points.csv'),root);
winners = ev_read_table(fullfile(inputs.map_folder,'winners.csv'),root);
assert(all(ismember(string(points.run_id),string(inputs.replay_pass_ids))), 'Missing map CLI replays.');
metrics = struct(); comparisons = {}; gaps = {};
for theta = 10:10:80
    p = points(points.theta == theta,:); w = winners(winners.theta == theta,:);
    [~,order] = sort(w.v); w = w(order,:);
    wanted = {'IKC'}; if theta <= 20, wanted{end+1} = 'OK'; end
    for j = 1:numel(wanted)
        line = wanted{j}; candidates = [];
        for k = 1:height(w)-1
            a = string(w.family(k)); b = string(w.family(k+1));
            if a == b, continue; end
            if strcmp(line,'OK')
                isPair = all(ismember([a b],string({inputs.drop_id,inputs.sleeve_id})));
            else
                isPair = any([a b] == string(inputs.plug_id));
            end
            if ~isPair, continue; end
            low = w.v(k); high = w.v(k+1);
            da = energyAt(p,a,low)-energyAt(p,b,low);
            db = energyAt(p,a,high)-energyAt(p,b,high);
            if ~isfinite(da) || ~isfinite(db) || da*db > 0 || da == db
                continue % A disappearance or gap is not an equal-energy boundary.
            end
            candidates(end+1) = low-da*(high-low)/(db-da); %#ok<SAGROW>
        end
        if numel(candidates) ~= 1
            gaps{end+1} = struct('boundary',line,'theta',theta, ...
                'reason','No unique equal-energy crossing within adjacent production winner cells.'); %#ok<SAGROW>
            continue
        end
        volume = candidates(1);
        for sourceItem = {'pof','paper'}
            source = sourceItem{1}; figure = 'fig16'; scale = .05;
            if strcmp(source,'paper'), figure = 'fig6'; scale = .1; end
            trace = [source '-' figure '-' line]; reference = boundaryAt(root,trace,theta);
            if ~isfinite(reference)
                gaps{end+1} = struct('boundary',line,'theta',theta,'trace',trace,'reason','Outside traced domain.'); %#ok<SAGROW>
                continue
            end
            name = sprintf('%s_%s_th%02d',source,line,theta);
            metrics.(name) = struct('value',(volume-reference)/scale,'reference',0,'unit','1','reference_unit','1');
            comparisons{end+1} = struct('metric',name,'theta',theta,'boundary',line, ...
                'engine_volume',volume,'published_volume',reference,'error',volume-reference, ...
                'uncertainty_unit',scale,'trace',trace); %#ok<SAGROW>
        end
    end
end
result = struct('metrics',metrics,'comparisons',{comparisons},'gaps',{gaps}, ...
    'run_ids',{inputs.replay_pass_ids},'map_artifacts',inputs.artifacts, ...
    'published_map_agreement','data/results/D-13.result.json', ...
    'method','Production existence output, then production energy stage. Crossings interpolate the energy difference between adjacent winner cells only when both candidate branches cover both volumes. A disappearance is never called energy equality. Signed errors are scaled by the predeclared A-10 0.05 V* and A-09 0.1 V*, and compared against the fixed J-03 unit bound.');
if ~isempty(gaps), result.status = 'partial'; end
ev_write_result('J-03',result,'matlab/circular_regime_comparisons.m',root,true);
fprintf('J-03: %d metrics, %d explicit map-coverage gaps\n',numel(fieldnames(metrics)),numel(gaps));

function value = energyAt(points,family,volume)
rows = points(string(points.family) == family,:);
[x,keep] = unique(rows.v); y = rows.energy(keep);
if numel(x) < 2, value = NaN; else, value = interp1(x,y,volume,'linear',NaN); end
end
function value = boundaryAt(root,name,theta)
table = ev_read_table(fullfile('figures',name,'trace.csv'),root);
if strcmp(table.Properties.VariableUnits{1},'deg'), angle=table{:,1}; volume=table{:,2};
else, volume=table{:,1}; angle=table{:,2}; end
[x,~,group] = unique(angle); y=accumarray(group,volume,[],@mean);
value=interp1(x,y,theta,'linear',NaN);
end
