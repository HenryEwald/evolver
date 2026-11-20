function tests = test_R4_1
% A closed-form, zero-flow oracle tests the solver without digitized data.
tests = functiontests(localfunctions);
end

function testHydrostaticOracle(testCase)
canonicalRoot = ev_project_root(mfilename('fullpath'));
oracleParameters = ev_read_inputs('R4.1',canonicalRoot);
oracleParameters.flow_m3_s = 0;
oracleParameters.down_samples = 16;
repository = fileparts(fileparts(canonicalRoot));
raw = fullfile(repository,'build-mcp-gui','task77','hydrostatic-oracle');
if ~isfolder(raw), mkdir(raw); end
oracleFolder = tempname(raw);
mkdir(oracleFolder);
mkdir(fullfile(oracleFolder,'matlab'));
mkdir(fullfile(oracleFolder,'data','inputs'));
copyfile(fullfile(canonicalRoot,'research.json'),fullfile(oracleFolder,'research.json'));
copyfile(fullfile(canonicalRoot,'matlab','R4_1.m'),fullfile(oracleFolder,'matlab','R4_1.m'));
ev_write_json(fullfile(oracleFolder,'data','inputs','R4.1.json'),oracleParameters);
run(fullfile(oracleFolder,'matlab','R4_1.m'));
oracleTable = ev_read_table('data/tables/R4.1-models.csv',oracleFolder);
verifyGreaterThan(testCase,height(oracleTable),0);
verifyEqual(testCase,sort(unique(string(oracleTable.variant))),sort(string(oracleParameters.variants(:))));
sampledDown = linspace(oracleParameters.down_radius_min_in,oracleParameters.down_radius_max_in,oracleParameters.down_samples)*oracleParameters.inch_m;
hydrostatic = oracleParameters.rho_kg_m3*oracleParameters.acceleration_m_s2*oracleParameters.dz_m;
sampledUp = oracleParameters.sigma_N_m./(oracleParameters.sigma_N_m./sampledDown-hydrostatic);
expectedRoots = nnz(isfinite(sampledUp) & sampledUp>=sampledDown & sampledUp<=oracleParameters.up_radius_max_in*oracleParameters.inch_m);
verifyEqual(testCase,height(oracleTable),numel(oracleParameters.variants)*expectedRoots);
downMeters = oracleTable.down_radius_in*oracleParameters.inch_m;
closedUp = oracleParameters.sigma_N_m./(oracleParameters.sigma_N_m./downMeters-hydrostatic);
computedUp = oracleTable.up_radius_in*oracleParameters.inch_m;
maximumRelativeError = max(abs(computedUp-closedUp)./closedUp);
verifyLessThanOrEqual(testCase,maximumRelativeError,1e-10);
% This immutable raw receipt is diagnostic, never a canonical target result.
ev_write_json(fullfile(oracleFolder,'oracle-check.json'),struct( ...
    'test','zero-flow hydrostatic closed form','relative_limit',1e-10, ...
    'maximum_relative_error',maximumRelativeError,'rows',height(oracleTable), ...
    'canonical_outputs_modified',false,'producer_script','matlab/test_R4_1.m'));
end
