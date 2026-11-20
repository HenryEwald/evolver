% Keep literal thesis constants and product reference constants side by side.
root = ev_project_root(mfilename('fullpath'));
inputs = ev_read_inputs('R2.2', root);
cases = inputs.cases;
metrics = struct();
rows = repmat(struct(),numel(cases),1);
for k = 1:numel(cases)
    c = cases(k);
    omega = sqrt(c.mu_m3_s2 / (c.body_radius_m + c.altitude_m)^3);
    canonical = sqrt(c.canonical_mu_m3_s2 / (c.body_radius_m + c.altitude_m)^3);
    % MCP references are recorded before this script runs, from real tool calls.
    literalCrosscheck = abs(omega-c.mcp_literal_omega_rad_s)/c.mcp_literal_omega_rad_s;
    canonicalCrosscheck = abs(canonical-c.mcp_canonical_omega_rad_s)/c.mcp_canonical_omega_rad_s;
    % acceleration_compute has compact output only (10 significant digits).
    % Compare that exact representation; do not claim a full-precision pass.
    assert(str2double(sprintf('%.10g',omega)) == c.mcp_literal_omega_rad_s);
    assert(str2double(sprintf('%.10g',canonical)) == c.mcp_canonical_omega_rad_s);
    metrics.(c.id) = struct('value',omega,'reference',c.published_omega_rad_s, ...
        'unit','rad/s','reference_unit','rad/s');
    rows(k).id = c.id;
    rows(k).omega_rad_s = omega;
    rows(k).published_omega_rad_s = c.published_omega_rad_s;
    rows(k).relative_published_error = abs(omega-c.published_omega_rad_s)/c.published_omega_rad_s;
    rows(k).canonical_omega_rad_s = canonical;
    rows(k).literal_mcp_relative_error = literalCrosscheck;
    rows(k).canonical_mcp_relative_error = canonicalCrosscheck;
end
T = struct2table(rows);
T.Properties.VariableUnits = {'1','rad/s','rad/s','1','rad/s','1','1'};
ev_write_table(T,'data/tables/R2.2.csv',root);
result = struct('metrics',metrics,'cases',rows, ...
    'citation','Eqs. 3.11 and 5.22-5.24', ...
    'method','Circular orbit using literal thesis constants. Canonical product constants reported separately; Mars radius explicitly 3390 km. MCP cross-check is exact equality after 10 significant digit serialization; raw differences are diagnostics, not full-precision passes.', ...
    'tables',{{'data/tables/R2.2.csv'}});
ev_write_result('R2.2',result,'matlab/R2_2.m',root);
disp(T);
