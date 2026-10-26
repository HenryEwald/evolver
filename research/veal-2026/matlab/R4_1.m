% Literal Chapter4 pressure balance; no MAPE/RMSE before human trace approval.
root = ev_project_root(mfilename('fullpath'));
inputs = ev_read_inputs('R4.1',root);
metrics = struct();
variants = struct();
down = linspace(inputs.down_radius_min_in,inputs.down_radius_max_in,inputs.down_samples);
rows = struct('variant',{},'down_radius_in',{},'up_radius_in',{},'residual_Pa',{});
counts = struct('variant',{},'down_radius_in',{},'sign_changing_roots',{});
for k = 1:numel(inputs.variants)
    name = inputs.variants{k};
    for j = 1:numel(down)
        roots = visibleRoots(down(j)*inputs.inch_m,name,inputs);
        counts(end+1) = struct('variant',name,'down_radius_in',down(j), ...
            'sign_changing_roots',numel(roots)); %#ok<SAGROW>
        for n = 1:numel(roots)
            rows(end+1) = struct('variant',name,'down_radius_in',down(j), ...
                'up_radius_in',roots(n)/inputs.inch_m, ...
                'residual_Pa',balance(roots(n),down(j)*inputs.inch_m,name,inputs)); %#ok<SAGROW>
        end
    end
    referenceRoots = visibleRoots(inputs.reference_down_radius_in*inputs.inch_m,name,inputs);
    variants.(name) = struct('metrics',struct(), ...
        'reference_down_radius_in',inputs.reference_down_radius_in, ...
        'reference_up_roots_in',referenceRoots/inputs.inch_m, ...
        'interpretation',inputs.interpretation);
end
T = struct2table(rows);
T.Properties.VariableUnits = {'1','in','in','Pa'};
ev_write_table(T,'data/tables/R4.1-models.csv',root);
C = struct2table(counts);
C.Properties.VariableUnits = {'1','in','1'};
ev_write_table(C,'data/tables/R4.1-root-counts.csv',root);
result = struct('status','partial','metrics',metrics,'variants',variants, ...
    'method','Literal Eq4.1 and Table4.1; branch-separated sign-change brackets. All visible roots retained; no fitted constant or forced root.', ...
    'limitations',inputs.analysis_choices,'figures',{{}}, ...
    'tables',{{'data/tables/R4.1-models.csv','data/tables/R4.1-root-counts.csv'}}, ...
    'mape_rmse','NOT COMPUTED: human approval required');
ev_write_result('R4.1',result,'matlab/R4_1.m',root);
fprintf('R4.1 literal two-variant diagnostic: %d roots, %d sampled cases; human review pending\n',height(T),height(C));

function roots = visibleRoots(rd,name,p)
h = p.vane_height_in*p.inch_m;
maximum = p.up_radius_max_in*p.inch_m;
intervals = [rd,min(h*(1-4*eps),maximum);max(rd,h*(1+4*eps)),maximum];
roots = [];
options = optimset('TolX',p.root_tol_m,'Display','off');
for branch = 1:size(intervals,1)
    lower = intervals(branch,1); upper = intervals(branch,2);
    if lower>=upper, continue; end
    grid = linspace(lower,upper,p.bracket_samples_per_branch);
    values = arrayfun(@(ru) balance(ru,rd,name,p),grid);
    for i = 1:numel(grid)-1
        if ~all(isfinite(values(i:i+1))), continue; end
        if values(i)==0
            candidate = grid(i);
        elseif sign(values(i))~=sign(values(i+1))
            candidate = fzero(@(ru) balance(ru,rd,name,p),grid(i:i+1),options);
        else
            continue;
        end
        residual = balance(candidate,rd,name,p);
        assert(isfinite(residual) && abs(residual)<=p.residual_limit_Pa, ...
            'evolver:rootResidual','Root fails fixed Pa residual: variant %s, Rdown %.17g m, Rup %.17g m, residual %.17g Pa.',name,rd,candidate,residual);
        if isempty(roots) || all(abs(roots-candidate)>p.root_tol_m)
            roots(end+1) = candidate; %#ok<AGROW>
        end
    end
end
roots = sort(roots);
end

function residual = balance(ru,rd,name,p)
h = p.vane_height_in*p.inch_m;
ad = (1-pi/4)*rd^2;
if ru<h
    if strcmp(name,'listing_A1'), au = (pi/4)*ru^2;
    else, au = (1-pi/4)*rd^2; end
else
    angle = acos(1-h/ru);
    au = 0.5*ru^2*angle-0.5*(ru-h)*sqrt(2*h*ru-h^2);
end
viscous = 2*p.mu_Pa_s*p.flow_m3_s*p.spacing_m^2*p.length_m/p.mean_area_m2^3;
residual = p.sigma_N_m*(1/rd-1/ru)-p.rho_kg_m3*p.acceleration_m_s2*p.dz_m ...
    -viscous-p.rho_kg_m3*p.flow_m3_s^2/2*(1/ad^2-1/au^2);
end
