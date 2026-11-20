function tests = test_ev_io
tests = functiontests(localfunctions);
end
function setup(test)
root = tempname; mkdir(root); test.TestData.root = root;
fid = fopen(fullfile(root, 'research.json'), 'w');
fprintf(fid, '%s', '{"kind":"evolver-research-project","format_version":1,"id":"fixture","targets":[]}'); fclose(fid);
mkdir(fullfile(root, 'matlab')); mkdir(fullfile(root, 'data', 'inputs'));
fid = fopen(fullfile(root, 'matlab', 'R3_1.m'), 'w'); fprintf(fid, '%% fixture\n'); fclose(fid);
fid = fopen(fullfile(root, 'data', 'inputs', 'R3.1.json'), 'w'); fprintf(fid, '{"radius":2}'); fclose(fid);
end
function teardown(test)
root = char(java.io.File(test.TestData.root).getCanonicalPath());
prefix = [char(java.io.File(tempdir).getCanonicalPath()) filesep];
assert(startsWith(lower(root), lower(prefix)), 'Cleanup must stay under tempdir.');
if isfolder(root), rmdir(root, 's'); end
end
function testRootAndInputs(test)
root = test.TestData.root;
test.verifyEqual(ev_project_root(fullfile(root, 'matlab')), char(java.io.File(root).getCanonicalPath()));
test.verifyEqual(ev_read_inputs('R3.1', root).radius, 2);
test.verifyError(@() ev_read_inputs('../escape', root), 'evolver:target');
test.verifyError(@() ev_project_path(root, '../escape.json'), 'evolver:path');
end
function testResultRoundtrip(test)
root = test.TestData.root;
evidence = struct('metrics', struct('height', struct('value', 1.2345678901234567, 'reference', 1.23, 'unit', 'm', 'reference_unit', 'm')));
[path, result] = ev_write_result('R3.1', evidence, 'matlab/R3_1.m', root);
decoded = jsondecode(fileread(path));
test.verifyEqual(decoded.metrics.height.value, evidence.metrics.height.value);
test.verifyEqual(decoded.target, 'R3.1'); test.verifyEqual(decoded.format_version, 1);
test.verifyEqual(decoded.producer.matlab_release, version('-release'));
test.verifyEqual(decoded.producer.script, 'matlab/R3_1.m');
test.verifyEqual(decoded.producer.script_sha256, 'ddb5d836d22d4d95b14ca8886f5b7d9ab4ef06deabd63fb3cee0540abe371e2b');
test.verifyEqual(result.producer, decoded.producer);
before = fileread(path);
test.verifyError(@() ev_write_result('R3.1', struct(), 'matlab/R3_1.m', root), 'evolver:overwrite');
test.verifyEqual(fileread(path), before);
ev_write_result('R3.1', evidence, 'matlab/R3_1.m', root, true);
end
function testTableRoundtrip(test)
root = test.TestData.root;
values = table([1.2345678901234567; -0.12345678901234567], [2; 3], 'VariableNames', {'height', 'volume'});
values.Properties.VariableUnits = {'m', 'm^3'};
metadata = ev_write_table(values, 'data/tables/precision.csv', root);
[read, sidecar] = ev_read_table('data/tables/precision.csv', root);
test.verifyEqual(read{:,:}, values{:,:}, 'AbsTol', 0);
test.verifyEqual(read.Properties.VariableNames, values.Properties.VariableNames);
test.verifyEqual(read.Properties.VariableUnits, values.Properties.VariableUnits);
test.verifyEqual(sidecar.csv_sha256, metadata.csv_sha256);
path = ev_project_path(root, 'data/tables/precision.csv'); before = fileread(path);
test.verifyError(@() ev_write_table(values, 'data/tables/precision.csv', root), 'evolver:overwrite');
test.verifyEqual(fileread(path), before);
end
function testCanonicalProducerPath(test)
root = test.TestData.root; mkdir(fullfile(root, 'source'));
fid = fopen(fullfile(root, 'source', 'Fake.m'), 'w'); fprintf(fid, '%% fixture\n'); fclose(fid);
test.verifyError(@() ev_write_result('R3.1', struct(), 'matlab/../source/Fake.m', root), 'evolver:script');
test.verifyFalse(isfile(fullfile(root, 'data', 'results', 'R3.1.result.json')));
end
function testUnitMismatch(test)
root = test.TestData.root;
values = table(1, 'VariableNames', {'height'}); values.Properties.VariableUnits = {'m'};
ev_write_table(values, 'data/tables/mismatch.csv', root);
path = ev_project_path(root, 'data/tables/mismatch.csv.json');
metadata = jsondecode(fileread(path)); metadata.units.height = 'cm'; ev_write_json(path, metadata, true);
test.verifyError(@() ev_read_table('data/tables/mismatch.csv', root), 'evolver:units');
end
