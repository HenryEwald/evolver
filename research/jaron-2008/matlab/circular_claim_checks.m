% C-06/J-14: finite sampled claims, always left at their human review gates.
% Inputs name a replayed circular-family-evidence JSON and the production map.
clear functions
root = ev_project_root(mfilename('fullpath'));
for targetItem = {'C-06','J-14'}
    target = targetItem{1}; inputs = ev_read_inputs(target, root);
    evidence = jsondecode(fileread(ev_project_path(root, inputs.family_evidence)));
    branches = {}; sphere = {}; half_comparisons = {}; run_ids = {};
    families = {'drop','sleeve','plug'};
    for f = 1:numel(families)
        family = families{f};
        if strcmp(family,'plug'), points = cells(evidence.plug_samples);
        else, points = cells(evidence.samples.(family)); end
        for theta = 10:10:80
            selected = points(cellfun(@(p) p.theta == theta, points));
            if isempty(selected), continue; end
            assert(all(cellfun(@(p) strcmp(p.replay,'pass'), selected)));
            volume = cellfun(@(p) decimal(p.volume), selected);
            energy = cellfun(@(p) decimal(p.energy), selected);
            [volume, keep] = unique(volume); energy = energy(keep); selected = selected(keep);
            slopes = diff(energy)./diff(volume);
            branches{end+1} = struct('family',family,'theta',theta,'volumes',volume, ...
                'energies',energy,'slopes',slopes,'successive_slope_changes',diff(slopes)); %#ok<SAGROW>
            for k = 1:numel(volume)
                point = selected{k}; run_ids{end+1} = point.run_id; %#ok<SAGROW>
                free = (36*pi*volume(k)^2)^(1/3);
                sphere{end+1} = struct('family',family,'theta',theta,'volume',volume(k), ...
                    'engine_energy',energy(k),'free_sphere_energy',free, ...
                    'sphere_minus_engine',free-energy(k),'run_id',point.run_id); %#ok<SAGROW>
                half = volume(k)/2;
                if half >= min(volume) && half <= max(volume) && numel(volume) >= 2
                    halfEnergy = interp1(volume,energy,half,'linear');
                    half_comparisons{end+1} = struct('family',family,'theta',theta, ...
                        'volume',volume(k),'one_energy',energy(k),'twice_half_energy',2*halfEnergy, ...
                        'one_minus_twice_half',energy(k)-2*halfEnergy, ...
                        'half_method','Linear interpolation between replayed samples, not a separate solve.', ...
                        'run_ids',{cellfun(@(p) p.run_id, selected, 'UniformOutput',false)}); %#ok<SAGROW>
                end
            end
        end
    end
    map = ev_read_table(fullfile(inputs.map_folder,'winners.csv'),root);
    annulus = strcmp(string(map.family),string(inputs.sleeve_id));
    annular_angles = unique(map.theta(annulus));
    result = struct('metrics',struct(),'branches',{branches}, ...
        'free_sphere_comparisons',{sphere},'one_versus_two_samples',{half_comparisons}, ...
        'annular_winner_angles',annular_angles,'run_ids',{unique(run_ids)}, ...
        'map_evidence',fullfile(inputs.map_folder,'winners.csv'), ...
        'plug_worked_evidence','data/results/C-07.result.json', ...
        'limitations',{{'Finite wetting samples cannot certify universal concavity or absence of other branches.', ...
        'Theta0 lies outside U-7 and was not simulated.', ...
        'Half-volume energies are interpolated, so their differences include unbounded interpolation error.', ...
        'A-13 annular geometric samples can be unstable; those samples are not stability certificates.', ...
        'Successive slope changes are raw sampled diagnostics; no concavity tolerance was invented.', ...
        'C-07 worked-example pressure discrepancy remains separate from its one-versus-two energy comparison.'}});
    ev_write_result(target,result,'matlab/circular_claim_checks.m',root,true);
    fprintf('%s finite evidence written; human review remains required.\n',target);
end

function out = cells(value)
if iscell(value), out = value; elseif isempty(value), out = {}; else, out = num2cell(value); end
end
function value = decimal(value)
if ischar(value) || isstring(value), value = str2double(value); end
assert(isnumeric(value) && isscalar(value) && isfinite(value));
end
